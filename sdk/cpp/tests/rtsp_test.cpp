#include "rtsp.hpp"

#include <gtest/gtest.h>

#include <chrono>

namespace opencctv {
namespace {

using rtsp::Clock;

// Checks that retry is due wait_ms after it failed: a little less, as time has passed since.
void expect_due_in(const rtsp::Retry& retry, long wait_ms) {
  auto left = std::chrono::duration_cast<std::chrono::milliseconds>(retry.next() - Clock::now());
  EXPECT_LE(left.count(), wait_ms);
  EXPECT_GT(left.count(), wait_ms - 100);
}

TEST(Retry, IsDueAtFirst) { EXPECT_TRUE(rtsp::Retry().due()); }

TEST(Retry, Waits250MsThen500MsThenASecond) {
  rtsp::Retry retry;
  retry.failed();
  EXPECT_FALSE(retry.due());
  expect_due_in(retry, 250);
  retry.failed();
  expect_due_in(retry, 500);
  retry.failed();
  expect_due_in(retry, 1000);
  retry.failed();
  expect_due_in(retry, 1000);
}

TEST(Retry, WaitsTheShortestTimeAgainAfterASuccess) {
  rtsp::Retry retry;
  for (int n = 0; n < 4; ++n) retry.failed();
  retry.succeeded();
  retry.failed();
  expect_due_in(retry, 250);
}

}  // namespace
}  // namespace opencctv
