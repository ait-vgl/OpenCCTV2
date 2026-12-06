#include "encoder.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <stdexcept>
#include <vector>

namespace opencctv {
namespace {

// H.264 NAL unit types (ITU-T H.264, table 7-1).
constexpr int kIdrSlice = 5;
constexpr int kSps = 7;
constexpr int kPps = 8;

// The NAL units in a packet of H.264 in Annex B form: each one follows a 00 00 01.
std::vector<std::vector<std::uint8_t>> nal_units(const AVPacket& packet) {
  const std::uint8_t* data = packet.data;
  std::vector<int> starts;
  for (int i = 0; i + 3 <= packet.size; ++i) {
    if (data[i] == 0 && data[i + 1] == 0 && data[i + 2] == 1) starts.push_back(i + 3);
  }
  std::vector<std::vector<std::uint8_t>> units;
  for (std::size_t k = 0; k < starts.size(); ++k) {
    int end = k + 1 < starts.size() ? starts[k + 1] - 3 : packet.size;
    units.emplace_back(data + starts[k], data + end);
  }
  return units;
}

// Whether a slice NAL unit is an I slice. The slice header starts with two Exp-Golomb
// numbers: first_mb_in_slice, then slice_type, where 2 and 7 mean I.
bool is_i_slice(const std::vector<std::uint8_t>& unit) {
  std::size_t bit = 8;  // skip the NAL header byte
  auto read_bit = [&] { return (unit.at(bit / 8) >> (7 - bit++ % 8)) & 1; };
  auto read_exp_golomb = [&] {
    int zeros = 0;
    while (read_bit() == 0) ++zeros;
    unsigned value = 1;
    for (int i = 0; i < zeros; ++i) value = value << 1 | read_bit();
    return value - 1;
  };
  read_exp_golomb();  // first_mb_in_slice
  return read_exp_golomb() % 5 == 2;
}

std::set<int> nal_types(const AVPacket& packet) {
  std::set<int> types;
  for (const auto& unit : nal_units(packet)) types.insert(unit.at(0) & 0x1f);
  return types;
}

// A frame with a pattern that changes a little with n, so it looks like video.
Frame test_frame(int width, int height, int n) {
  Frame frame(width, height);
  for (int y = 0; y < height; ++y) {
    for (int x = 0; x < width * 3; ++x) {
      frame.data[y * frame.stride + x] = static_cast<std::uint8_t>(x + y + n);
    }
  }
  return frame;
}

constexpr std::int64_t kFrameUs = 40'000;  // 25 frames a second

TEST(Encoder, RejectsOddOrEmptySizes) {
  EXPECT_THROW(Encoder(641, 480), std::invalid_argument);
  EXPECT_THROW(Encoder(640, 481), std::invalid_argument);
  EXPECT_THROW(Encoder(0, 480), std::invalid_argument);
}

TEST(Encoder, OneFrameInOnePacketOut) {
  Encoder encoder(320, 240);
  for (int n = 0; n < 10; ++n) {
    EXPECT_EQ(encoder.encode(test_frame(320, 240, n), n * kFrameUs).size(), 1u);
  }
}

TEST(Encoder, FirstFrameIsAKeyframeWithStreamParameters) {
  Encoder encoder(320, 240);
  auto packets = encoder.encode(test_frame(320, 240, 0), 0);
  ASSERT_EQ(packets.size(), 1u);
  EXPECT_TRUE(packets[0]->flags & AV_PKT_FLAG_KEY);
  auto types = nal_types(*packets[0]);
  EXPECT_TRUE(types.contains(kSps));
  EXPECT_TRUE(types.contains(kPps));
  EXPECT_TRUE(types.contains(kIdrSlice));
}

TEST(Encoder, StreamIsConstrainedBaselineAtABrowserLevel) {
  Encoder encoder(1280, 720);
  auto packets = encoder.encode(test_frame(1280, 720, 0), 0);
  for (const auto& unit : nal_units(*packets.at(0))) {
    if ((unit.at(0) & 0x1f) != kSps) continue;
    EXPECT_EQ(unit.at(1), 66);       // profile_idc: baseline
    EXPECT_TRUE(unit.at(2) & 0x40);  // constraint_set1_flag: constrained baseline
    EXPECT_LE(unit.at(3), 31);       // level_idc: 3.1 or lower for 720p at 25 fps
    return;
  }
  FAIL() << "no SPS in the first packet";
}

TEST(Encoder, StreamParametersAreInExtradataToo) {
  Encoder encoder(320, 240);
  EXPECT_GT(encoder.context().extradata_size, 0);
}

TEST(Encoder, NoBFrames) {
  Encoder encoder(320, 240);
  EXPECT_EQ(encoder.context().has_b_frames, 0);  // no frames held back for reordering
  for (int n = 0; n < 50; ++n) {
    for (const auto& packet : encoder.encode(test_frame(320, 240, n), n * kFrameUs)) {
      EXPECT_EQ(packet->pts, n * kFrameUs);  // frames come out in order, at once
      EXPECT_EQ(packet->dts, packet->pts);
    }
  }
}

TEST(Encoder, KeyframeEveryTwoSecondsWithStreamParameters) {
  Encoder encoder(320, 240);
  std::vector<std::int64_t> keyframes;
  for (int n = 0; n < 125; ++n) {  // 5 seconds
    for (const auto& packet : encoder.encode(test_frame(320, 240, n), n * kFrameUs)) {
      if (!(packet->flags & AV_PKT_FLAG_KEY)) continue;
      keyframes.push_back(packet->pts);
      auto types = nal_types(*packet);
      EXPECT_TRUE(types.contains(kSps) && types.contains(kPps) && types.contains(kIdrSlice))
          << "keyframe at " << packet->pts << " us";
    }
  }
  EXPECT_EQ(keyframes, (std::vector<std::int64_t>{0, 2'000'000, 4'000'000}));
}

TEST(Encoder, SceneCutsAddNoIFrames) {
  Encoder encoder(320, 240);
  Frame dark(320, 240);
  Frame bright(320, 240);
  for (std::size_t i = 0; i < bright.data.size(); ++i) {
    bright.data[i] = static_cast<std::uint8_t>(i * 7919 % 251);  // busy, unlike dark
  }
  std::vector<std::int64_t> keyframes;
  for (int n = 0; n < 125; ++n) {  // 5 seconds, cutting between the two every 5 frames
    const Frame& frame = n / 5 % 2 == 0 ? dark : bright;
    for (const auto& packet : encoder.encode(frame, n * kFrameUs)) {
      if (packet->flags & AV_PKT_FLAG_KEY) {
        keyframes.push_back(packet->pts);
        continue;
      }
      for (const auto& unit : nal_units(*packet)) {
        if ((unit.at(0) & 0x1f) == 1) {
          EXPECT_FALSE(is_i_slice(unit)) << "I slice at " << packet->pts << " us";
        }
      }
    }
  }
  EXPECT_EQ(keyframes, (std::vector<std::int64_t>{0, 2'000'000, 4'000'000}));
}

TEST(Encoder, KeyframeOnRequest) {
  Encoder encoder(320, 240);
  encoder.encode(test_frame(320, 240, 0), 0);
  auto between = encoder.encode(test_frame(320, 240, 1), kFrameUs);
  EXPECT_FALSE(between.at(0)->flags & AV_PKT_FLAG_KEY);
  encoder.request_keyframe();
  auto requested = encoder.encode(test_frame(320, 240, 2), 2 * kFrameUs);
  EXPECT_TRUE(requested.at(0)->flags & AV_PKT_FLAG_KEY);
  EXPECT_TRUE(nal_types(*requested.at(0)).contains(kIdrSlice));
}

TEST(Encoder, PaddedRowsAreFine) {
  Encoder encoder(320, 240);
  Frame frame;
  frame.width = 320;
  frame.height = 240;
  frame.stride = 320 * 3 + 64;
  frame.data.resize(static_cast<std::size_t>(frame.stride) * 240);
  EXPECT_EQ(encoder.encode(frame, 0).size(), 1u);
}

TEST(Encoder, RejectsFramesOfAnotherSize) {
  Encoder encoder(320, 240);
  EXPECT_THROW(encoder.encode(Frame(640, 480), 0), std::invalid_argument);
}

TEST(Encoder, RejectsStrideShorterThanARow) {
  Encoder encoder(320, 240);
  Frame frame(320, 240);
  frame.stride = 320 * 3 - 1;
  EXPECT_THROW(encoder.encode(frame, 0), std::invalid_argument);
}

TEST(Encoder, RejectsTooLittleData) {
  Encoder encoder(320, 240);
  Frame frame(320, 240);
  frame.data.pop_back();
  EXPECT_THROW(encoder.encode(frame, 0), std::invalid_argument);
}

}  // namespace
}  // namespace opencctv
