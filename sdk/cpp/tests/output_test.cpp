#include "opencctv/output.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <stdexcept>
#include <thread>
#include <utility>
#include <vector>

#include "tcp_servers.hpp"

// These tests need no media server. Publishing to MediaMTX, and reconnecting, are tested
// in integration_test.cpp.

namespace opencctv {
namespace {

using test::HangUpServer;

TEST(Output, KeepsItsUrl) {
  Output output("rtsp://mediamtx:8554/demo/cam1/video");
  EXPECT_EQ(output.url(), "rtsp://mediamtx:8554/demo/cam1/video");
}

TEST(Output, ServerTroubleIsNotAnError) {
  HangUpServer server;
  Output output(server.url());
  for (int n = 0; n < 10; ++n) EXPECT_NO_THROW(output.write(Frame(320, 240)));
}

TEST(Output, RetriesAfter250MsThen500MsThenEverySecond) {
  using Clock = std::chrono::steady_clock;
  HangUpServer server;
  Output output(server.url());

  // Writes a frame every 10 ms, noting when each new connection attempt came. The exact
  // waits are tested in rtsp_test.cpp; the bounds here leave room for a busy machine.
  std::vector<Clock::time_point> attempts;
  auto start = Clock::now();
  while (attempts.size() < 4 && Clock::now() - start < std::chrono::seconds(5)) {
    output.write(Frame(320, 240));
    if (server.connections() > static_cast<int>(attempts.size())) attempts.push_back(Clock::now());
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }

  ASSERT_EQ(attempts.size(), 4u);  // at about 0, 250 ms, 750 ms and 1750 ms
  auto gap_ms = [&](int n) {
    return std::chrono::duration_cast<std::chrono::milliseconds>(attempts[n] - attempts[n - 1])
        .count();
  };
  EXPECT_GE(gap_ms(1), 250);
  EXPECT_LT(gap_ms(1), 500);
  EXPECT_GE(gap_ms(2), 500);
  EXPECT_LT(gap_ms(2), 800);
  EXPECT_GE(gap_ms(3), 1000);
  EXPECT_LT(gap_ms(3), 1300);
}

TEST(Output, RejectsOddSize) {
  Output output("rtsp://127.0.0.1:1/test/video");
  EXPECT_THROW(output.write(Frame(321, 240)), std::invalid_argument);
}

TEST(Output, RestartsAtOnceOnASizeChange) {
  HangUpServer server;
  Output output(server.url());
  output.write(Frame(320, 240));
  EXPECT_NO_THROW(output.write(Frame(640, 480)));
  EXPECT_EQ(server.connections(), 2);  // a new stream connects without waiting to retry
}

TEST(Output, ARejectedFrameLeavesTheStreamAlone) {
  HangUpServer server;
  Output output(server.url());
  output.write(Frame(320, 240));
  EXPECT_THROW(output.write(Frame(321, 240)), std::invalid_argument);
  EXPECT_EQ(server.connections(), 1);  // no restart, which would have connected at once
}

TEST(Output, CanBeMoved) {
  HangUpServer server;
  Output first(server.url());
  Output second = std::move(first);
  EXPECT_EQ(second.url(), server.url());
  second.write(Frame(320, 240));
  EXPECT_EQ(server.connections(), 1);
}

}  // namespace
}  // namespace opencctv
