#include "opencctv/output.hpp"

#include <algorithm>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <utility>

#include "encoder.hpp"
#include "libav.hpp"

namespace opencctv {
namespace {

using Clock = std::chrono::steady_clock;

// How long connecting, or sending one frame, may take before the connection is treated as
// lost (decision 0001). A frame normally goes out in well under a millisecond.
constexpr auto kNetworkDeadline = std::chrono::seconds(2);
// The wait between attempts to reach the media server (decision 0001).
constexpr auto kRetryInterval = std::chrono::seconds(1);

// Why a network call failed, in words.
std::string reason(int error) {
  if (error == AVERROR_EXIT) return "no answer within 2 s";  // the deadline cut it short
  return libav::error_text(error);
}

}  // namespace

// Everything behind an Output: the encoder, the RTSP connection, and the clock that times
// frames. The connection (muxer) is null while the media server can't be reached.
struct Output::Stream {
  std::string url;
  std::optional<Encoder> encoder;  // made on the first frame, from its size
  libav::FormatContextPtr muxer;
  Clock::time_point start;         // when the first frame was written
  std::int64_t last_time_us = -1;  // the last frame's timestamp
  Clock::time_point next_connect;  // no reconnecting before this
  Clock::time_point deadline;      // FFmpeg gives up on a blocking call after this
  bool reported_trouble = false;   // whether the current outage has been reported

  explicit Stream(std::string url) : url(std::move(url)) {}
  ~Stream() { disconnect(/*lost=*/false); }

  void write(const Frame& frame);
  bool connect();
  void disconnect(bool lost);
  void report_trouble(const std::string& what, const std::string& why);

  // FFmpeg calls this during blocking calls; returning 1 makes the call give up.
  static int past_deadline(void* stream) {
    return Clock::now() > static_cast<Stream*>(stream)->deadline ? 1 : 0;
  }
};

void Output::Stream::write(const Frame& frame) {
  auto now = Clock::now();
  if (!encoder) {
    encoder.emplace(frame.width, frame.height);
    start = now;
    next_connect = now;
  }
  encoder->check(frame);

  // Timestamps come from the clock and always increase.
  auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - start).count();
  std::int64_t time_us = std::max<std::int64_t>(elapsed, last_time_us + 1);
  last_time_us = time_us;

  if (!muxer) {
    if (now < next_connect) return;  // the frame is dropped
    if (!connect()) {
      next_connect = Clock::now() + kRetryInterval;
      return;
    }
  }

  auto packets = encoder->encode(frame, time_us);
  AVStream* video = muxer->streams[0];
  deadline = Clock::now() + kNetworkDeadline;
  for (auto& packet : packets) {
    av_packet_rescale_ts(packet.get(), encoder->context().time_base, video->time_base);
    packet->stream_index = video->index;
    int sent = av_write_frame(muxer.get(), packet.get());
    // Over TCP, FFmpeg's RTSP muxer doesn't report a send cut short by the deadline, so a
    // server that stops reading is caught by the clock instead.
    bool late = Clock::now() > deadline;
    if (sent < 0 || late) {
      report_trouble("lost the connection to", late ? reason(AVERROR_EXIT) : reason(sent));
      disconnect(/*lost=*/true);
      next_connect = Clock::now();  // try again with the next frame
      return;
    }
  }
}

bool Output::Stream::connect() {
  AVFormatContext* format = nullptr;
  int made = avformat_alloc_output_context2(&format, nullptr, "rtsp", url.c_str());
  if (made < 0) {
    report_trouble("can't publish to", reason(made));
    return false;
  }
  libav::FormatContextPtr connection(format);
  connection->interrupt_callback = {&Stream::past_deadline, this};

  AVStream* video = avformat_new_stream(connection.get(), nullptr);
  if (video == nullptr) throw std::bad_alloc();
  int described = avcodec_parameters_from_context(video->codecpar, &encoder->context());
  if (described < 0) throw std::runtime_error("can't describe the video: " + reason(described));
  video->time_base = encoder->context().time_base;

  AVDictionary* options = nullptr;
  av_dict_set(&options, "rtsp_transport", "tcp", 0);
  deadline = Clock::now() + kNetworkDeadline;
  int opened = avformat_write_header(connection.get(), &options);  // connects and announces
  av_dict_free(&options);
  if (opened < 0) {
    report_trouble("can't publish to", reason(opened));
    return false;
  }

  muxer = std::move(connection);
  encoder->request_keyframe();  // a new connection starts from a keyframe
  libav::log("publishing to " + url);
  reported_trouble = false;
  return true;
}

// Ends the RTSP session and closes the connection. After a lost connection there's no one to
// say goodbye to, so it doesn't wait.
void Output::Stream::disconnect(bool lost) {
  if (!muxer) return;
  deadline = lost ? Clock::now() : Clock::now() + kNetworkDeadline;
  av_write_trailer(muxer.get());  // closes the connection even when cut short
  muxer.reset();
}

void Output::Stream::report_trouble(const std::string& what, const std::string& why) {
  if (reported_trouble) return;  // once per outage, not on every retry
  libav::log(what + " " + url + " (" + why + "); retrying every second");
  reported_trouble = true;
}

Output::Output(std::string url) : stream_(std::make_unique<Stream>(std::move(url))) {}
Output::~Output() = default;
Output::Output(Output&&) noexcept = default;
Output& Output::operator=(Output&&) noexcept = default;

void Output::write(const Frame& frame) { stream_->write(frame); }

const std::string& Output::url() const { return stream_->url; }

}  // namespace opencctv
