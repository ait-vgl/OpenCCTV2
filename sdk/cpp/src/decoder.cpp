#include "decoder.hpp"

#include <stdexcept>
#include <string>

namespace opencctv {
namespace {

// Throws std::runtime_error with FFmpeg's text if code is an error.
void check_ffmpeg(int code, const std::string& action) {
  if (code < 0) throw std::runtime_error(action + ": " + libav::error_text(code));
}

}  // namespace

Decoder::Decoder(const AVCodecParameters& stream, AVRational time_base) : time_base_(time_base) {
  libav::quiet_ffmpeg_logs();
  const AVCodec* codec = avcodec_find_decoder(stream.codec_id);
  if (codec == nullptr) {
    throw std::runtime_error(std::string("no decoder for ") + avcodec_get_name(stream.codec_id));
  }
  context_.reset(avcodec_alloc_context3(codec));
  picture_.reset(av_frame_alloc());
  if (!context_ || !picture_) throw std::bad_alloc();
  check_ffmpeg(avcodec_parameters_to_context(context_.get(), &stream), "can't set up a decoder");
  context_->pkt_timebase = time_base;
  // Either of these alone keeps frame threading off; decision 0001 asks for both.
  context_->flags |= AV_CODEC_FLAG_LOW_DELAY;
  context_->thread_type = FF_THREAD_SLICE;
  context_->thread_count = 0;  // as many as there are cores
  check_ffmpeg(avcodec_open2(context_.get(), codec, nullptr), "can't open a decoder");
}

std::optional<Frame> Decoder::decode(const AVPacket& packet) {
  // A damaged packet is skipped, not an error: in a live stream, the next keyframe repairs
  // the picture.
  if (avcodec_send_packet(context_.get(), &packet) == AVERROR(ENOMEM)) throw std::bad_alloc();

  std::optional<Frame> frame;
  while (avcodec_receive_frame(context_.get(), picture_.get()) == 0) {
    frame = to_bgr(*picture_);
    av_frame_unref(picture_.get());
  }
  return frame;
}

Frame Decoder::to_bgr(const AVFrame& picture) {
  converter_.reset(sws_getCachedContext(converter_.release(), picture.width, picture.height,
                                        static_cast<AVPixelFormat>(picture.format), picture.width,
                                        picture.height, AV_PIX_FMT_BGR24, SWS_BILINEAR, nullptr,
                                        nullptr, nullptr));
  if (!converter_) throw std::runtime_error("can't convert decoded video to BGR");

  Frame frame(picture.width, picture.height);
  std::uint8_t* rows[] = {frame.data.data()};
  const int strides[] = {frame.stride};
  sws_scale(converter_.get(), picture.data, picture.linesize, 0, picture.height, rows, strides);
  if (picture.best_effort_timestamp != AV_NOPTS_VALUE) {
    frame.pts_us = av_rescale_q(picture.best_effort_timestamp, time_base_, {1, 1'000'000});
  }
  return frame;
}

}  // namespace opencctv
