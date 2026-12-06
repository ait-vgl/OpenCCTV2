#include "opencctv/input.hpp"

#include <gtest/gtest.h>
#include <signal.h>
#include <unistd.h>

#include <chrono>
#include <cstdlib>
#include <thread>

#include "opencctv/node.hpp"
#include "stop.hpp"
#include "tcp_servers.hpp"

// These tests need no media server. Reading from MediaMTX is tested in integration_test.cpp.
//
// A stop request can't be undone, so each test that makes one runs in a child process: a
// death test. Each child exits with code 0 if all went as expected.

namespace opencctv {
namespace {

using std::chrono::milliseconds;
using Clock = std::chrono::steady_clock;

// Sends this process SIGTERM after a while, from another thread, as `docker stop` would.
void send_sigterm_after(milliseconds wait) {
  std::thread([wait] {
    std::this_thread::sleep_for(wait);
    kill(getpid(), SIGTERM);
  }).detach();
}

TEST(Input, KeepsItsUrl) {
  Input input("rtsp://mediamtx:8554/demo/cam1/video");
  EXPECT_EQ(input.url(), "rtsp://mediamtx:8554/demo/cam1/video");
}

TEST(InputDeathTest, ReadReturnsNothingOnceStopped) {
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  EXPECT_EXIT(
      {
        handle_stop_signals();
        raise(SIGTERM);
        Input input("rtsp://127.0.0.1:1/test/video");
        std::exit(input.read() ? 1 : 0);
      },
      testing::ExitedWithCode(0), "");
}

TEST(InputDeathTest, StopEndsAWaitingRead) {
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  EXPECT_EXIT(
      {
        handle_stop_signals();
        test::HangUpServer server;  // so read() keeps retrying
        Input input(server.url());
        // Attempts at 0, 0.25 and 0.75 s; the next would be at 1.75 s. The signal comes in
        // between, and read() must not wait for that attempt to notice it.
        send_sigterm_after(milliseconds(1000));
        auto start = Clock::now();
        bool nothing = !input.read();
        bool soon = Clock::now() - start < milliseconds(1300);
        std::exit(nothing && soon ? 0 : 1);
      },
      testing::ExitedWithCode(0), "");
}

TEST(InputDeathTest, RetriesWaitLongerUpToASecond) {
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  EXPECT_EXIT(
      {
        handle_stop_signals();
        test::HangUpServer server;
        Input input(server.url());
        // Attempts at 0, 0.25, 0.75, 1.75, 2.75 and 3.75 s: the wait doubles, then stays at
        // a second. Without the limit, the fifth attempt would wait until 3.75 s.
        send_sigterm_after(milliseconds(4250));
        input.read();
        std::exit(server.connections() == 6 ? 0 : 1);
      },
      testing::ExitedWithCode(0), "");
}

TEST(InputDeathTest, ASecondSignalEndsTheProcess) {
  GTEST_FLAG_SET(death_test_style, "threadsafe");
  EXPECT_EXIT(
      {
        handle_stop_signals();
        raise(SIGTERM);  // asks to stop
        raise(SIGINT);   // ends the process, even as a container's PID 1
        std::exit(0);
      },
      testing::ExitedWithCode(128 + SIGINT), "");
}

}  // namespace
}  // namespace opencctv
