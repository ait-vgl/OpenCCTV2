#include "opencctv/output.hpp"

#include <algorithm>
#include <chrono>
#include <optional>
#include <stdexcept>
#include <utility>

#include "encoder.hpp"
#include "libav.hpp"
#include "log.hpp"
#include "rtsp.hpp"

namespace opencctv {
namespace {

using rtsp::Clock;

// How long connecting, or sending one frame, may take before the connection is treated as
// lost (decision 0001). A frame normally goes out in well under a millisecond.
constexpr auto kNetworkDeadline = std::chrono::seconds(2);

}  // namespace

// Everything behind an Output: the encoder, the RTSP connection (muxer), and the clock that
// times frames. The muxer is null while the media server can't be reached.
struct Output::Impl {
  std::string url;
  rtsp::Deadline deadline;         // before muxer: closing the muxer still calls it
  std::optional<Encoder> encoder;  // for the current frame size
  libav::OutputFormatPtr muxer;
  Clock::time_point start;         // when the first frame was written
  std::int64_t last_time_us = -1;  // the last frame's timestamp
  rtsp::Retry retry;
  TroubleLog trouble_log;

  explicit Impl(std::string url) : url(std::move(url)) {
    libav::quiet_ffmpeg_logs();  // before the first connection, which may fail noisily
  }
  ~Impl() { disconnect(); }

  void write(const Frame& frame);
  void restart(const Frame& frame);
  bool connect();
  void send(const Frame& frame, std::int64_t time_us);
  void disconnect(Clock::duration goodbye = kNetworkDeadline);
  void report_trouble(const std::string& what, int error);
};

void Output::Impl::write(const Frame& frame) {
  if (!encoder) {
    encoder.emplace(frame.width, frame.height);
  } else if (frame.width != encoder->context().width || frame.height != encoder->context().height) {
    restart(frame);
  }
  encoder->check(frame);

  auto now = Clock::now();
  if (last_time_us < 0) start = now;

  // Timestamps come from the clock and always increase.
  auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(now - start).count();
  std::int64_t time_us = std::max<std::int64_t>(elapsed, last_time_us + 1);
  last_time_us = time_us;

  if (!muxer) {
    if (!retry.due()) return;  // the frame is dropped
    if (!connect()) {
      retry.failed();
      return;
    }
  }
  send(frame, time_us);
}

// A stream keeps one size, so a frame of another size starts a new stream: viewers then
// reconnect and see the new size. This happens when an input's source restarts at a new size.
void Output::Impl::restart(const Frame& frame) {
  // Make the new encoder first: a frame that can't be encoded throws here, before the stream
  // that is working is touched.
  Encoder resized(frame.width, frame.height);
  resized.check(frame);
  log("frame size changed from " + size_text(encoder->context().width, encoder->context().height) +
      " to " + size_text(frame.width, frame.height) + "; restarting " + url + " at the new size");
  disconnect();
  encoder = std::move(resized);
  retry = {};  // connect at once, even during an outage: the old wait was for the old stream
}

bool Output::Impl::connect() {
  AVFormatContext* format = nullptr;
  int made = avformat_alloc_output_context2(&format, nullptr, "rtsp", url.c_str());
  if (made < 0) {
    report_trouble("can't publish to", made);
    return false;
  }
  libav::OutputFormatPtr connection(format);
  deadline.watch(*connection);

  AVStream* video = avformat_new_stream(connection.get(), nullptr);
  if (video == nullptr) throw std::bad_alloc();
  libav::check(avcodec_parameters_from_context(video->codecpar, &encoder->context()),
               "can't describe the video");
  video->time_base = encoder->context().time_base;

  AVDictionary* options = rtsp::options();
  deadline.start(kNetworkDeadline);
  int opened = avformat_write_header(connection.get(), &options);  // connects and announces
  av_dict_free(&options);
  if (opened < 0) {
    report_trouble("can't publish to", opened);
    return false;
  }

  muxer = std::move(connection);
  encoder->request_keyframe();  // a new connection starts from a keyframe
  trouble_log.working("publishing to " + url);
  return true;
}

void Output::Impl::send(const Frame& frame, std::int64_t time_us) {
  AVStream* video = muxer->streams[0];
  deadline.start(kNetworkDeadline);
  for (auto& packet : encoder->encode(frame, time_us)) {
    av_packet_rescale_ts(packet.get(), encoder->context().time_base, video->time_base);
    packet->stream_index = video->index;
    int sent = av_write_frame(muxer.get(), packet.get());
    if (sent < 0 || deadline.passed()) {
      report_trouble("lost the connection to", sent < 0 ? sent : AVERROR_EXIT);
      disconnect(/*goodbye=*/Clock::duration::zero());  // no one is listening
      retry.failed();
      return;
    }
  }
  retry.succeeded();
}

// Ends the RTSP session and closes the connection, waiting up to goodbye for the server to
// hear that the session ended. Once the plugin is asked to stop it doesn't wait: closing the
// connection ends the session too.
void Output::Impl::disconnect(Clock::duration goodbye) {
  if (!muxer) return;
  deadline.start(goodbye);
  av_write_trailer(muxer.get());  // closes the connection even when cut short
  muxer.reset();
}

void Output::Impl::report_trouble(const std::string& what, int error) {
  trouble_log.trouble(what + " " + url + " (" + libav::error_text(error) + "); retrying");
}

Output::Output(std::string url) : impl_(std::make_unique<Impl>(std::move(url))) {}
Output::~Output() = default;
Output::Output(Output&&) noexcept = default;
Output& Output::operator=(Output&&) noexcept = default;

void Output::write(const Frame& frame) { impl_->write(frame); }

const std::string& Output::url() const { return impl_->url; }

}  // namespace opencctv
