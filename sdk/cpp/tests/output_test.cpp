#include "opencctv/output.hpp"

#include <gtest/gtest.h>

#include <chrono>
#include <stdexcept>
#include <thread>
#include <utility>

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

TEST(Output, RetriesAtMostOnceASecond) {
  HangUpServer server;
  Output output(server.url());
  for (int n = 0; n < 25; ++n) output.write(Frame(320, 240));
  EXPECT_EQ(server.connections(), 1);  // the other frames were dropped without trying

  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  output.write(Frame(320, 240));
  EXPECT_EQ(server.connections(), 2);
}

TEST(Output, RejectsOddSize) {
  Output output("rtsp://127.0.0.1:1/test/video");
  EXPECT_THROW(output.write(Frame(321, 240)), std::invalid_argument);
}

TEST(Output, RejectsASizeChange) {
  Output output("rtsp://127.0.0.1:1/test/video");
  output.write(Frame(320, 240));
  EXPECT_THROW(output.write(Frame(640, 480)), std::invalid_argument);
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
