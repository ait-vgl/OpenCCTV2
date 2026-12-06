#pragma once

#include <cstdint>
#include <vector>

#include "libav.hpp"
#include "opencctv/frame.hpp"

namespace opencctv {

// Encodes BGR frames as H.264 that a browser can play live (decision 0001):
//
// - constrained baseline profile, which every WebRTC browser decodes;
// - zero-latency tuning and no B-frames, so each frame comes out as soon as it goes in;
// - a keyframe every two seconds, and no others, so a new viewer soon has a picture to start
//   from and the bit rate stays even;
// - the stream parameters (SPS and PPS) with every keyframe, so a viewer can start at any of
//   them. They are also in the codec's extradata, for the RTSP session description.
//
// Internal to the SDK: Output uses it.
class Encoder {
 public:
  static constexpr std::int64_t kKeyframeIntervalUs = 2'000'000;

  // Width and height must be even, because the encoder stores colour at half resolution.
  // Throws std::invalid_argument if they aren't.
  Encoder(int width, int height);

  // The codec settings, to describe the stream to a muxer. Its time base is microseconds.
  const AVCodecContext& context() const { return *context_; }

  // Throws std::invalid_argument unless frame has this encoder's size and enough data.
  void check(const Frame& frame) const;

  // Makes the next frame a keyframe, so a new connection can start from it.
  void request_keyframe() { keyframe_requested_ = true; }

  // Encodes a frame shown at time_us (microseconds, increasing from call to call). Returns the
  // packets that are ready: with zero-latency tuning, one for each frame.
  std::vector<libav::PacketPtr> encode(const Frame& frame, std::int64_t time_us);

 private:
  libav::CodecContextPtr context_;
  libav::ScalerPtr converter_;  // BGR to the encoder's YUV 4:2:0
  libav::FramePtr picture_;     // the converted frame
  bool keyframe_requested_ = true;
  std::int64_t last_keyframe_us_ = 0;
};

}  // namespace opencctv
