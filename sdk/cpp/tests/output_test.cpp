#include "opencctv/output.hpp"

#include <arpa/inet.h>
#include <gtest/gtest.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>

// These tests need no media server. Publishing to MediaMTX, and reconnecting, are tested
// with a reader in the input tests.

namespace opencctv {
namespace {

// A TCP server on a free local port that hangs up on everyone and counts how many tried.
class HangUpServer {
 public:
  HangUpServer() {
    listener_ = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    socklen_t size = sizeof address;
    if (listener_ < 0 || bind(listener_, reinterpret_cast<sockaddr*>(&address), size) != 0 ||
        listen(listener_, 16) != 0 ||
        getsockname(listener_, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
      throw std::runtime_error("can't start the test server");
    }
    port_ = ntohs(address.sin_port);
    thread_ = std::thread([this] { serve(); });
  }

  ~HangUpServer() {
    stop_ = true;
    thread_.join();
    close(listener_);
  }

  std::string url() const { return "rtsp://127.0.0.1:" + std::to_string(port_) + "/test/video"; }
  int connections() const { return connections_; }

 private:
  void serve() {
    while (!stop_) {
      pollfd waiting{listener_, POLLIN, 0};
      if (poll(&waiting, 1, 10) <= 0) continue;
      int client = accept(listener_, nullptr, nullptr);
      if (client < 0) continue;
      ++connections_;
      close(client);
    }
  }

  int listener_ = -1;
  int port_ = 0;
  std::atomic<bool> stop_ = false;
  std::atomic<int> connections_ = 0;
  std::thread thread_;
};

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
