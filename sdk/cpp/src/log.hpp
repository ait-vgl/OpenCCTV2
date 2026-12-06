#pragma once

#include <iostream>
#include <string>

namespace opencctv {

// Prints one line to stderr, prefixed like every message from the SDK.
inline void log(const std::string& message) { std::cerr << "opencctv: " << message << '\n'; }

// A frame size for messages, e.g. "640x480".
inline std::string size_text(int width, int height) {
  return std::to_string(width) + "x" + std::to_string(height);
}

// Reports a stream's trouble once per outage, not on every retry.
class TroubleLog {
 public:
  // Logs message, unless this outage has been reported already.
  void trouble(const std::string& message) {
    if (!reported_) log(message);
    reported_ = true;
  }

  // Logs message, and ends the outage: the next trouble is reported again.
  void working(const std::string& message) {
    log(message);
    reported_ = false;
  }

 private:
  bool reported_ = false;
};

}  // namespace opencctv
