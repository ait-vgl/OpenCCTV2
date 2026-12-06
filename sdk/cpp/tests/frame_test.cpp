#include "opencctv/frame.hpp"

#include <gtest/gtest.h>

#include <stdexcept>

namespace opencctv {
namespace {

TEST(Frame, DefaultIsEmpty) {
  Frame frame;
  EXPECT_EQ(frame.width, 0);
  EXPECT_EQ(frame.height, 0);
  EXPECT_EQ(frame.stride, 0);
  EXPECT_EQ(frame.pts_us, 0);
  EXPECT_TRUE(frame.data.empty());
}

TEST(Frame, SizedFrameIsBlackAndTightlyPacked) {
  Frame frame(4, 2);
  EXPECT_EQ(frame.width, 4);
  EXPECT_EQ(frame.height, 2);
  EXPECT_EQ(frame.stride, 12);  // 4 pixels * 3 bytes
  ASSERT_EQ(frame.data.size(), 24u);
  for (auto byte : frame.data) EXPECT_EQ(byte, 0);
}

TEST(Frame, NegativeSizeThrows) {
  EXPECT_THROW(Frame(-1, 2), std::invalid_argument);
  EXPECT_THROW(Frame(4, -2), std::invalid_argument);
}

}  // namespace
}  // namespace opencctv
