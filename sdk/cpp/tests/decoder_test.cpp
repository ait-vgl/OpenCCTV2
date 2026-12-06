#include "decoder.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <cstdlib>
#include <vector>

#include "encoder.hpp"

namespace opencctv {
namespace {

constexpr std::int64_t kFrameUs = 40'000;  // 25 frames a second
constexpr AVRational kMicroseconds = {1, 1'000'000};

// A frame of one colour.
Frame solid_frame(int width, int height, std::uint8_t blue, std::uint8_t green, std::uint8_t red) {
  Frame frame(width, height);
  for (std::size_t i = 0; i < frame.data.size(); i += 3) {
    frame.data[i] = blue;
    frame.data[i + 1] = green;
    frame.data[i + 2] = red;
  }
  return frame;
}

// A decoder for what encoder produces, as a reader would set it up from a stream.
Decoder decoder_for(const Encoder& encoder) {
  AVCodecParameters* stream = avcodec_parameters_alloc();
  avcodec_parameters_from_context(stream, &encoder.context());
  Decoder decoder(*stream, kMicroseconds);
  avcodec_parameters_free(&stream);
  return decoder;
}

// The packets for count frames at 25 frames a second, each a little brighter.
std::vector<libav::PacketPtr> encode_frames(Encoder& encoder, int count) {
  std::vector<libav::PacketPtr> packets;
  for (int n = 0; n < count; ++n) {
    auto frame = solid_frame(320, 240, n, n, n);
    for (auto& packet : encoder.encode(frame, n * kFrameUs)) packets.push_back(std::move(packet));
  }
  return packets;
}

TEST(Decoder, KeepsSizeAndColour) {
  Encoder encoder(320, 240);
  Decoder decoder = decoder_for(encoder);
  auto packets = encoder.encode(solid_frame(320, 240, 200, 100, 50), 0);
  auto frame = decoder.decode(*packets.at(0));
  ASSERT_TRUE(frame);
  EXPECT_EQ(frame->width, 320);
  EXPECT_EQ(frame->height, 240);
  EXPECT_EQ(frame->stride, 320 * 3);
  const std::uint8_t* middle = &frame->data[120 * frame->stride + 160 * 3];
  EXPECT_NEAR(middle[0], 200, 6);  // blue
  EXPECT_NEAR(middle[1], 100, 6);  // green
  EXPECT_NEAR(middle[2], 50, 6);   // red
}

TEST(Decoder, OnePacketInOneFrameOutWithItsTime) {
  Encoder encoder(320, 240);
  Decoder decoder = decoder_for(encoder);
  auto packets = encode_frames(encoder, 10);
  for (std::size_t n = 0; n < packets.size(); ++n) {
    auto frame = decoder.decode(*packets[n]);
    ASSERT_TRUE(frame) << "no frame for packet " << n;
    EXPECT_EQ(frame->pts_us, static_cast<std::int64_t>(n) * kFrameUs);
  }
}

TEST(Decoder, StartsAtAKeyframe) {
  Encoder encoder(320, 240);
  Decoder decoder = decoder_for(encoder);
  auto packets = encode_frames(encoder, 60);  // keyframes at frame 0 and frame 50 (2 s)
  ASSERT_TRUE(packets.at(50)->flags & AV_PKT_FLAG_KEY);
  for (int n = 10; n < 50; ++n) {  // joining part-way through, as a late reader does
    EXPECT_FALSE(decoder.decode(*packets[n])) << "a frame from packet " << n;
  }
  for (int n = 50; n < 60; ++n) EXPECT_TRUE(decoder.decode(*packets[n]));
}

TEST(Decoder, SkipsGarbage) {
  Encoder encoder(320, 240);
  Decoder decoder = decoder_for(encoder);
  libav::PacketPtr garbage(av_packet_alloc());
  ASSERT_EQ(av_new_packet(garbage.get(), 1000), 0);
  for (int i = 0; i < 1000; ++i) garbage->data[i] = static_cast<std::uint8_t>(i * 7919 % 251);
  EXPECT_FALSE(decoder.decode(*garbage));

  auto packets = encode_frames(encoder, 3);
  for (const auto& packet : packets) EXPECT_TRUE(decoder.decode(*packet));
}

}  // namespace
}  // namespace opencctv
