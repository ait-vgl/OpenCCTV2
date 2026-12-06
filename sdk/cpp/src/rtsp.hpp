#pragma once

// What Input and Output share about talking to the media server over RTSP (decision 0001):
// a deadline on every blocking FFmpeg call, retries that wait 250 ms, 500 ms, then a second,
// and TCP as the transport. Internal to the SDK.

#include <algorithm>
#include <chrono>

#include "libav.hpp"
#include "opencctv/node.hpp"

namespace opencctv::rtsp {

using Clock = std::chrono::steady_clock;

// A time limit for FFmpeg's blocking calls on one connection. Hook it into the connection with
// watch(), start() it before each call, and check passed() after each one: FFmpeg's RTSP code
// can report success when the deadline cut a call short.
class Deadline {
 public:
  Deadline() = default;
  Deadline(const Deadline&) = delete;  // FFmpeg keeps a pointer to it
  Deadline& operator=(const Deadline&) = delete;

  void watch(AVFormatContext& connection) {
    connection.interrupt_callback = {&Deadline::interrupt, this};
  }
  void start(Clock::duration limit) { end_ = Clock::now() + limit; }
  bool passed() const { return Clock::now() > end_; }

 private:
  // FFmpeg calls this during blocking calls, and gives up when it returns 1: once the
  // deadline has passed, or the plugin has been asked to stop.
  static int interrupt(void* deadline) {
    return stop_requested() || static_cast<Deadline*>(deadline)->passed() ? 1 : 0;
  }

  Clock::time_point end_;
};

// When to try connecting again: at once the first time, then 250 ms after a failure, 500 ms
// after the next, and then every second (decision 0001: at least once a second).
class Retry {
 public:
  bool due() const { return Clock::now() >= next_; }
  Clock::time_point next() const { return next_; }

  void failed() {
    next_ = Clock::now() + wait_;
    wait_ = std::min<Clock::duration>(wait_ * 2, kLastWait);
  }
  // After video got through: the next failure waits the shortest time again.
  void succeeded() { wait_ = kFirstWait; }

 private:
  static constexpr Clock::duration kFirstWait = std::chrono::milliseconds(250);
  static constexpr Clock::duration kLastWait = std::chrono::seconds(1);

  Clock::time_point next_;  // the clock's epoch: due at once
  Clock::duration wait_ = kFirstWait;
};

// Options for opening an RTSP connection: RTP carried inside the TCP connection, which gets
// through Docker networks and firewalls where UDP may not. Free them with av_dict_free().
inline AVDictionary* options() {
  AVDictionary* options = nullptr;
  av_dict_set(&options, "rtsp_transport", "tcp", 0);
  return options;
}

}  // namespace opencctv::rtsp
