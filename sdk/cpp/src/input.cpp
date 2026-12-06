#include "opencctv/input.hpp"

#include <chrono>
#include <thread>
#include <utility>

#include "decoder.hpp"
#include "libav.hpp"
#include "log.hpp"
#include "opencctv/node.hpp"
#include "rtsp.hpp"

namespace opencctv {
namespace {

// How long connecting, or waiting for the next packet, may take before the stream is treated
// as lost (decision 0001). Generous, so a slow source isn't mistaken for a dead one; a source
// slower than one frame in 5 s would be. Looking up the server's name isn't covered: FFmpeg
// can't cut that short.
constexpr auto kNetworkDeadline = std::chrono::seconds(5);

}  // namespace

// Everything behind an Input: the RTSP connection (demuxer), the decoder and the retry
// timing. The demuxer is null while the stream can't be reached.
struct Input::Impl {
  std::string url;
  rtsp::Deadline deadline;  // before demuxer: closing the demuxer still calls it
  libav::InputFormatPtr demuxer;
  std::optional<Decoder> decoder;
  int video_index = -1;
  libav::PacketPtr packet{av_packet_alloc()};
  rtsp::Retry retry;
  bool reading = false;  // whether a frame has come since connecting
  TroubleLog trouble_log;

  explicit Impl(std::string url) : url(std::move(url)) {
    if (!packet) throw std::bad_alloc();
    libav::quiet_ffmpeg_logs();  // before the first connection, which may fail noisily
  }

  std::optional<Frame> read();
  bool connect();
  void wait_to_connect() const;
};

std::optional<Frame> Input::Impl::read() {
  while (!stop_requested()) {
    if (!demuxer) {
      wait_to_connect();
      if (stop_requested()) break;
      if (!connect()) {
        retry.failed();
        continue;
      }
    }

    deadline.start(kNetworkDeadline);
    int got = av_read_frame(demuxer.get(), packet.get());
    if (got < 0 || deadline.passed()) {
      av_packet_unref(packet.get());
      if (stop_requested()) break;
      trouble_log.trouble("lost " + url + " (" + libav::error_text(got < 0 ? got : AVERROR_EXIT) +
                          "); reconnecting");
      demuxer.reset();  // closes the connection
      retry.failed();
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
      retry.succeeded();
      return frame;
    }
  }
  return std::nullopt;
}

bool Input::Impl::connect() {
  AVFormatContext* format = avformat_alloc_context();
  if (format == nullptr) throw std::bad_alloc();
  deadline.watch(*format);

  AVDictionary* options = rtsp::options();
  deadline.start(kNetworkDeadline);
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
  // about the stream, and read() would then return those frames in a late burst (decision
  // 0001). The session description says what the codec is; the decoder learns the rest from
  // the stream itself.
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

// Sleeps until it's time to connect, waking early if the plugin is asked to stop.
void Input::Impl::wait_to_connect() const {
  while (!stop_requested() && !retry.due()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }
}

Input::Input(std::string url) : impl_(std::make_unique<Impl>(std::move(url))) {}
Input::~Input() = default;
Input::Input(Input&&) noexcept = default;
Input& Input::operator=(Input&&) noexcept = default;

std::optional<Frame> Input::read() { return impl_->read(); }

const std::string& Input::url() const { return impl_->url; }

}  // namespace opencctv
