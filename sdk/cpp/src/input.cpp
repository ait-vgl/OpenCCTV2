#include "opencctv/input.hpp"

#include <algorithm>
#include <chrono>
#include <thread>
#include <utility>

#include "decoder.hpp"
#include "libav.hpp"
#include "log.hpp"
#include "opencctv/node.hpp"

namespace opencctv {
namespace {

using Clock = std::chrono::steady_clock;
using std::chrono::milliseconds;

// How long connecting, or waiting for the next packet, may take before the stream is treated
// as lost (decision 0001). Generous, so a slow source isn't mistaken for a dead one; a source
// slower than one frame in 5 s would be. Looking up the server's name isn't covered: FFmpeg
// can't cut that short.
constexpr auto kNetworkDeadline = std::chrono::seconds(5);
// The wait before reconnecting doubles from the first to the last, then stays there
// (decision 0001: at least once a second).
constexpr auto kFirstRetryWait = milliseconds(250);
constexpr auto kLastRetryWait = milliseconds(1000);

}  // namespace

// Everything behind an Input: the RTSP connection (demuxer), the decoder and the retry
// timing. The demuxer is null while the stream can't be reached.
struct Input::Stream {
  std::string url;
  libav::InputFormatPtr demuxer;
  std::optional<Decoder> decoder;
  int video_index = -1;
  libav::PacketPtr packet{av_packet_alloc()};
  Clock::time_point next_connect = Clock::now();  // no connecting before this
  Clock::duration retry_wait = kFirstRetryWait;
  Clock::time_point deadline;  // FFmpeg gives up on a blocking call after this
  bool reading = false;        // whether a frame has come since connecting
  TroubleLog trouble_log;

  explicit Stream(std::string url) : url(std::move(url)) {
    if (!packet) throw std::bad_alloc();
    libav::quiet_ffmpeg_logs();  // before the first connection, which may fail noisily
  }

  std::optional<Frame> read();
  bool connect();
  void retry_later();
  void wait_to_connect() const;

  // FFmpeg calls this during blocking calls; returning 1 makes the call give up.
  static int past_deadline(void* stream) {
    return stop_requested() || Clock::now() > static_cast<Stream*>(stream)->deadline ? 1 : 0;
  }
};

std::optional<Frame> Input::Stream::read() {
  while (!stop_requested()) {
    if (!demuxer) {
      wait_to_connect();
      if (stop_requested()) break;
      if (!connect()) {
        retry_later();
        continue;
      }
    }

    deadline = Clock::now() + kNetworkDeadline;
    int got = av_read_frame(demuxer.get(), packet.get());
    // FFmpeg's RTSP demuxer can return without an error when the deadline cuts a read short,
    // so a stream that stops sending is caught by the clock instead.
    bool late = Clock::now() > deadline;
    if (got < 0 || late) {
      av_packet_unref(packet.get());
      if (stop_requested()) break;
      trouble_log.trouble("lost " + url + " (" + libav::error_text(late ? AVERROR_EXIT : got) +
                          "); reconnecting");
      demuxer.reset();  // closes the connection
      retry_later();
      continue;
    }

    std::optional<Frame> frame;
    {
      std::unique_ptr<AVPacket, decltype(&av_packet_unref)> done(packet.get(), av_packet_unref);
      if (packet->stream_index == video_index) frame = decoder->decode(*packet);
    }  // the packet is emptied here, even if decode() throws
    if (frame) {
      if (!reading) trouble_log.working("reading " + url);
      reading = true;
      retry_wait = kFirstRetryWait;
      return frame;
    }
  }
  return std::nullopt;
}

bool Input::Stream::connect() {
  AVFormatContext* format = avformat_alloc_context();
  if (format == nullptr) throw std::bad_alloc();
  format->interrupt_callback = {&Stream::past_deadline, this};

  AVDictionary* options = nullptr;
  av_dict_set(&options, "rtsp_transport", "tcp", 0);
  deadline = Clock::now() + kNetworkDeadline;
  int opened = avformat_open_input(&format, url.c_str(), nullptr, &options);  // frees on error
  av_dict_free(&options);
  if (opened < 0) {
    if (!stop_requested()) {
      trouble_log.trouble("can't read " + url + " (" + libav::error_text(opened) + "); retrying");
    }
    return false;
  }
  libav::InputFormatPtr opened_demuxer(format);

  // No avformat_find_stream_info() here. It reads ahead, up to seconds of video, to learn
  // about the stream, and read() would then return those frames in a late burst (Milestone 0).
  // The session description says what the codec is; the decoder learns the rest from the
  // stream itself.
  int index = av_find_best_stream(format, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
  if (index < 0) {
    trouble_log.trouble("can't read " + url + " (it has no video); retrying");
    return false;
  }
  decoder.emplace(*format->streams[index]->codecpar, format->streams[index]->time_base);
  video_index = index;
  demuxer = std::move(opened_demuxer);
  reading = false;
  return true;
}

// Waits longer after each failure, up to the last wait; read() resets it once frames come.
void Input::Stream::retry_later() {
  next_connect = Clock::now() + retry_wait;
  retry_wait = std::min<Clock::duration>(retry_wait * 2, kLastRetryWait);
}

// Sleeps until it's time to connect, waking early if the plugin is asked to stop.
void Input::Stream::wait_to_connect() const {
  while (!stop_requested() && Clock::now() < next_connect) {
    std::this_thread::sleep_for(milliseconds(20));
  }
}

Input::Input(std::string url) : stream_(std::make_unique<Stream>(std::move(url))) {}
Input::~Input() = default;
Input::Input(Input&&) noexcept = default;
Input& Input::operator=(Input&&) noexcept = default;

std::optional<Frame> Input::read() { return stream_->read(); }

const std::string& Input::url() const { return stream_->url; }

}  // namespace opencctv
