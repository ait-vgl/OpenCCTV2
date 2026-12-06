#pragma once

#include <optional>

#include "libav.hpp"
#include "opencctv/frame.hpp"

namespace opencctv {

// Decodes one video stream to BGR frames, with as little delay as possible (decision 0001):
//
// - low-delay decoding, and threads that split up one frame (slice threading), never threads
//   that work on several frames at once (frame threading), which hold frames back;
// - nothing comes out before the first keyframe, so a reader that joins a stream part-way
//   through starts with a clean picture. FFmpeg's H.264 decoder does this itself; a test
//   checks that it still does.
//
// Internal to the SDK: Input uses it.
class Decoder {
 public:
  // stream describes the video (codec and its settings); timestamps are in time_base units.
  // Throws std::runtime_error if FFmpeg can't decode it.
  Decoder(const AVCodecParameters& stream, AVRational time_base);

  // Decodes one packet. Returns the frame it completes, if any, with pts_us in microseconds.
  std::optional<Frame> decode(const AVPacket& packet);

 private:
  Frame to_bgr(const AVFrame& picture);

  libav::CodecContextPtr context_;
  libav::FramePtr picture_;     // the decoded frame, before conversion
  libav::ScalerPtr converter_;  // to BGR; remade if the size changes
  AVRational time_base_;
};

}  // namespace opencctv
