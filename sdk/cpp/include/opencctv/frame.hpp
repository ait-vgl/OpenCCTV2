#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace opencctv {

// One video frame: BGR pixels, 3 bytes per pixel, row after row.
//
// Row y starts at data.data() + y * stride. stride can be larger than width * 3 when rows
// are padded. With OpenCV, a frame wraps without copying:
//   cv::Mat image(frame.height, frame.width, CV_8UC3, frame.data.data(), frame.stride);
struct Frame {
  int width = 0;
  int height = 0;
  int stride = 0;           // bytes from the start of one row to the start of the next
  std::int64_t pts_us = 0;  // presentation time, in microseconds
  std::vector<std::uint8_t> data;

  Frame() = default;

  // A black frame of the given size, with rows packed tightly (stride = width * 3).
  Frame(int width, int height)
      : width(width), height(height), stride(width * 3), data(checked_size(width, height)) {}

 private:
  static std::size_t checked_size(int width, int height) {
    if (width < 0 || height < 0) throw std::invalid_argument("frame size can't be negative");
    return static_cast<std::size_t>(width) * 3 * static_cast<std::size_t>(height);
  }
};

}  // namespace opencctv
