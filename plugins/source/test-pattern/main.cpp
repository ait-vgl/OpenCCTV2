// test-pattern: a simulated camera.
//
// It draws a few shapes moving over a still background, with the node's name and the time,
// and publishes the frames on its "video" output. The shapes give motion analytics something
// to find, and the clock shows at a glance whether the video is live.

#include <algorithm>
#include <chrono>
#include <cmath>
#include <format>
#include <numbers>
#include <opencctv/node.hpp>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <string>
#include <thread>

namespace {

using Clock = std::chrono::steady_clock;

// A dark blue gradient with a faint grid. Drawn once; each frame starts as a copy of it.
cv::Mat make_background(int width, int height) {
  cv::Mat image(height, width, CV_8UC3);
  for (int y = 0; y < height; ++y) {
    double down = static_cast<double>(y) / height;  // 0 at the top, nearly 1 at the bottom
    image.row(y).setTo(cv::Scalar(90 - 40 * down, 45 - 15 * down, 25));  // BGR
  }
  int step = std::max(8, std::min(width, height) / 8);
  cv::Scalar grid(110, 70, 45);
  for (int x = step; x < width; x += step) cv::line(image, {x, 0}, {x, height - 1}, grid);
  for (int y = step; y < height; y += step) cv::line(image, {0, y}, {width - 1, y}, grid);
  return image;
}

// Goes from 0 to 1 and back to 0 once every period seconds.
double bounce(double seconds, double period) {
  double phase = std::fmod(seconds / period, 1.0);
  return phase < 0.5 ? 2 * phase : 2 - 2 * phase;
}

// Three shapes, each moving its own way, placed by the time alone so that their speed doesn't
// depend on the frame rate.
void draw_shapes(cv::Mat& image, double seconds) {
  int width = image.cols;
  int height = image.rows;
  double size = std::min(width, height);

  // A circle bouncing around the whole picture.
  int radius = std::max(2, static_cast<int>(size * 0.08));
  cv::Point circle(radius + static_cast<int>(bounce(seconds, 7) * (width - 2 * radius)),
                   radius + static_cast<int>(bounce(seconds, 5) * (height - 2 * radius)));
  cv::circle(image, circle, radius, cv::Scalar(0, 140, 255), cv::FILLED, cv::LINE_AA);

  // A rectangle sliding from side to side across the lower half, and slowly up and down. If it
  // kept to one line, it would cover each pixel there so often that a background model, like
  // the motion analytic's, would learn it as background and stop seeing it.
  cv::Size box(static_cast<int>(size * 0.25), static_cast<int>(size * 0.15));
  cv::Point corner(
      static_cast<int>(bounce(seconds, 9) * (width - box.width)),
      static_cast<int>(height * 0.5 + bounce(seconds, 23) * (height * 0.5 - box.height)));
  cv::rectangle(image, cv::Rect(corner, box), cv::Scalar(80, 200, 60), cv::FILLED, cv::LINE_AA);

  // A square circling the centre, turning as it goes.
  double angle = 2 * std::numbers::pi * seconds / 6;
  cv::Point2f centre(width / 2.0f + static_cast<float>(size * 0.3 * std::cos(angle)),
                     height / 2.0f + static_cast<float>(size * 0.3 * std::sin(angle)));
  float side = static_cast<float>(size * 0.1);
  cv::RotatedRect square(centre, {side, side}, static_cast<float>(angle * 180 / std::numbers::pi));
  cv::Point2f corners[4];
  square.points(corners);
  cv::Point points[4];
  std::copy(corners, corners + 4, points);
  cv::fillConvexPoly(image, points, 4, cv::Scalar(200, 60, 200), cv::LINE_AA);
}

// White text with a dark outline, readable over anything.
void draw_text(cv::Mat& image, const std::string& text, cv::Point origin, double scale) {
  int thickness = std::max(1, static_cast<int>(std::lround(2 * scale)));
  cv::putText(image, text, origin, cv::FONT_HERSHEY_SIMPLEX, scale, cv::Scalar(0, 0, 0),
              thickness + 2 * std::max(1, thickness / 2), cv::LINE_AA);
  cv::putText(image, text, origin, cv::FONT_HERSHEY_SIMPLEX, scale, cv::Scalar(255, 255, 255),
              thickness, cv::LINE_AA);
}

// The node's name at the top left, and the time (UTC, to the millisecond) at the bottom left.
void draw_labels(cv::Mat& image, const std::string& node_id) {
  double scale = std::min(image.rows / 720.0, image.cols / 1280.0);  // 1 at 1280x720
  int margin = static_cast<int>(24 * scale) + 2;
  draw_text(image, node_id, {margin, margin + static_cast<int>(40 * scale)}, 1.4 * scale);

  auto now = std::chrono::floor<std::chrono::milliseconds>(std::chrono::system_clock::now());
  draw_text(image, std::format("{:%F %T} UTC", now), {margin, image.rows - margin}, scale);
}

}  // namespace

int main() {
  opencctv::Node node;  // reads the environment; exits with code 2 if it's wrong
  int width = node.config().at("width").get<int>();
  int height = node.config().at("height").get<int>();
  int fps = node.config().at("fps").get<int>();
  opencctv::Output& output = node.output("video");

  const cv::Mat background = make_background(width, height);
  opencctv::Frame frame(width, height);
  // Drawing into image draws into frame: they share pixels. Draw into it, or copyTo() it;
  // assigning another Mat to it would leave frame behind, and black.
  cv::Mat image(height, width, CV_8UC3, frame.data.data(), frame.stride);

  // Frame n is due n / fps seconds after start.
  const auto began = Clock::now();
  auto start = began;
  long long n = 0;
  while (!opencctv::stop_requested()) {
    background.copyTo(image);
    draw_shapes(image, std::chrono::duration<double>(Clock::now() - began).count());
    draw_labels(image, node.id());
    output.write(frame);

    ++n;
    auto due = start + std::chrono::microseconds(n * 1'000'000 / fps);
    auto now = Clock::now();
    if (now < due) {
      std::this_thread::sleep_until(due);
    } else {
      // Late, e.g. while write() waited for the media server, or fps is more than this
      // machine can draw and encode: count again from now, rather than rush to catch up.
      start = now;
      n = 0;
    }
  }
}
