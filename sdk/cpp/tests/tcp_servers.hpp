#pragma once

// Small TCP servers for tests: one that hangs up on everyone, and a proxy that can freeze.

#include <arpa/inet.h>
#include <netdb.h>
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
#include <vector>

namespace opencctv::test {

// Listens on a free port on 127.0.0.1. Returns the socket and sets port.
inline int listen_on_free_port(int& port) {
  int listener = socket(AF_INET, SOCK_STREAM, 0);
  sockaddr_in address{};
  address.sin_family = AF_INET;
  address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  socklen_t size = sizeof address;
  if (listener < 0 || bind(listener, reinterpret_cast<sockaddr*>(&address), size) != 0 ||
      listen(listener, 16) != 0 ||
      getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size) != 0) {
    if (listener >= 0) close(listener);
    throw std::runtime_error("can't start a test server");
  }
  port = ntohs(address.sin_port);
  return listener;
}

// Whether a socket has something to accept or read within 10 ms.
inline bool ready(int socket) {
  pollfd waiting{socket, POLLIN, 0};
  return poll(&waiting, 1, 10) > 0;
}

// A server on a free local port that hangs up on everyone and counts how many tried.
class HangUpServer {
 public:
  HangUpServer() : listener_(listen_on_free_port(port_)), thread_([this] { serve(); }) {}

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
      if (!ready(listener_)) continue;
      int client = accept(listener_, nullptr, nullptr);
      if (client < 0) continue;
      ++connections_;
      close(client);
    }
  }

  int port_ = 0;
  int listener_;
  std::atomic<bool> stop_ = false;
  std::atomic<int> connections_ = 0;
  std::thread thread_;
};

// Passes TCP connections through to host:port, and can freeze: while frozen it accepts and
// forwards nothing, the way a hung server or a broken network looks from outside.
// One thread does everything, with blocking sends: simple, and fast enough for a few test
// streams.
class FreezableProxy {
 public:
  FreezableProxy(std::string host, int port)
      : host_(std::move(host)),
        upstream_port_(port),
        listener_(listen_on_free_port(port_)),
        thread_([this] { run(); }) {}

  ~FreezableProxy() {
    stop_ = true;
    thread_.join();
    close(listener_);
  }

  int port() const { return port_; }
  void freeze() { frozen_ = true; }
  void thaw() { frozen_ = false; }

 private:
  struct Pair {
    int client;
    int upstream;
  };

  void run() {
    std::vector<Pair> pairs;
    while (!stop_) {
      if (frozen_) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        continue;
      }
      std::vector<pollfd> sockets{{listener_, POLLIN, 0}};
      for (const auto& pair : pairs) {
        sockets.push_back({pair.client, POLLIN, 0});
        sockets.push_back({pair.upstream, POLLIN, 0});
      }
      if (poll(sockets.data(), sockets.size(), 10) <= 0) continue;

      std::vector<Pair> open;
      for (std::size_t i = 0; i < pairs.size(); ++i) {
        const Pair& pair = pairs[i];
        if (forward(sockets[1 + 2 * i], pair.upstream) &&
            forward(sockets[2 + 2 * i], pair.client)) {
          open.push_back(pair);
        } else {
          close(pair.client);
          close(pair.upstream);
        }
      }
      pairs = open;

      if (sockets[0].revents & POLLIN) {
        int client = accept(listener_, nullptr, nullptr);
        int upstream = connect_upstream();
        if (client >= 0 && upstream >= 0) {
          pairs.push_back({client, upstream});
        } else {
          if (client >= 0) close(client);
          if (upstream >= 0) close(upstream);
        }
      }
    }
    for (const auto& pair : pairs) {
      close(pair.client);
      close(pair.upstream);
    }
  }

  // Moves what is waiting on one socket to the other. False once either end has closed.
  static bool forward(const pollfd& from, int to) {
    if (!(from.revents & (POLLIN | POLLHUP | POLLERR))) return true;
    char buffer[64 * 1024];
    ssize_t size = recv(from.fd, buffer, sizeof buffer, 0);
    for (ssize_t sent = 0; size > 0 && sent < size;) {
      ssize_t now = send(to, buffer + sent, size - sent, MSG_NOSIGNAL);
      if (now <= 0) return false;
      sent += now;
    }
    return size > 0;
  }

  int connect_upstream() const {
    addrinfo hints{};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* found = nullptr;
    if (getaddrinfo(host_.c_str(), std::to_string(upstream_port_).c_str(), &hints, &found) != 0) {
      return -1;
    }
    int upstream = socket(AF_INET, SOCK_STREAM, 0);
    if (upstream >= 0 && connect(upstream, found->ai_addr, found->ai_addrlen) != 0) {
      close(upstream);
      upstream = -1;
    }
    freeaddrinfo(found);
    return upstream;
  }

  std::string host_;
  int upstream_port_;
  int port_ = 0;
  int listener_;
  std::atomic<bool> stop_ = false;
  std::atomic<bool> frozen_ = false;
  std::thread thread_;
};

}  // namespace opencctv::test
