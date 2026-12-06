#pragma once

// Small helpers for FFmpeg's C libraries (libav*): owning pointers that free what FFmpeg
// allocates, and error text. Internal to the SDK: plugins never see FFmpeg.

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/log.h>
#include <libswscale/swscale.h>
}

#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>

namespace opencctv::libav {

struct CodecContextDeleter {
  void operator()(AVCodecContext* context) const { avcodec_free_context(&context); }
};
struct FrameDeleter {
  void operator()(AVFrame* frame) const { av_frame_free(&frame); }
};
struct PacketDeleter {
  void operator()(AVPacket* packet) const { av_packet_free(&packet); }
};
struct ScalerDeleter {
  void operator()(SwsContext* scaler) const { sws_freeContext(scaler); }
};
struct OutputFormatDeleter {
  void operator()(AVFormatContext* format) const { avformat_free_context(format); }
};
struct InputFormatDeleter {
  void operator()(AVFormatContext* format) const { avformat_close_input(&format); }
};

using CodecContextPtr = std::unique_ptr<AVCodecContext, CodecContextDeleter>;
using FramePtr = std::unique_ptr<AVFrame, FrameDeleter>;
using PacketPtr = std::unique_ptr<AVPacket, PacketDeleter>;
using ScalerPtr = std::unique_ptr<SwsContext, ScalerDeleter>;
using OutputFormatPtr = std::unique_ptr<AVFormatContext, OutputFormatDeleter>;  // a muxer
using InputFormatPtr = std::unique_ptr<AVFormatContext, InputFormatDeleter>;    // a demuxer

// FFmpeg's description of an error code, e.g. "Connection refused".
inline std::string error_text(int code) {
  // The SDK cuts blocking calls short with an interrupt callback, which FFmpeg reports as
  // "Immediate exit requested".
  if (code == AVERROR_EXIT) return "no answer in time";
  char text[AV_ERROR_MAX_STRING_SIZE] = {};
  av_make_error_string(text, sizeof text, code);
  return text;
}

// Throws std::runtime_error, e.g. "can't open a decoder: Invalid data", if code is an error.
inline void check(int code, const std::string& action) {
  if (code < 0) throw std::runtime_error(action + ": " + error_text(code));
}

// Turns off FFmpeg's own log lines. While a stream is down, FFmpeg would print an error on
// every retry; the SDK reports each problem once instead, with FFmpeg's error text.
// The setting is process-wide, so it also quiets FFmpeg inside other libraries a plugin uses,
// such as OpenCV's video I/O.
inline void quiet_ffmpeg_logs() {
  static std::once_flag once;
  std::call_once(once, [] { av_log_set_level(AV_LOG_FATAL); });
}

}  // namespace opencctv::libav
