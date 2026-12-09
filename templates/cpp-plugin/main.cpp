// my-plugin: an analytic that passes video through and writes its node's name in a corner.
//
// A starting point for a plugin of your own: replace the work in the loop with yours. The
// plugins in plugins/ are fuller examples: test-pattern (a source), motion (an analytic) and
// snapshot (a sink).

#include <algorithm>
#include <opencctv/node.hpp>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <string>

int main() {
  // Node reads everything the plugin is given: its node id, its settings and its stream URLs
  // (docs/plugin-contract.md). If any is missing or malformed, the plugin stops with exit
  // code 2 and a message saying what's wrong.
  opencctv::Node node;

  // Settings are the node's, from the pipeline. The CLI checks them against plugin.json's
  // "config" and fills in its defaults. Read each as an int, double, bool or std::string;
  // for objects and arrays, use node.config().
  std::string corner = node.setting<std::string>("corner");

  // Ports are named as in plugin.json.
  opencctv::Input& input = node.input("video");
  opencctv::Output& output = node.output("video");

  // read() waits for the next frame, and returns nothing once the plugin is asked to stop, so
  // the loop ends and the plugin exits with code 0. It returns every frame in order: if your
  // work takes longer than one frame time, the plugin falls behind live.
  while (auto frame = input.read()) {
    // A Frame holds BGR pixels. This cv::Mat shares them, so drawing into it draws into the
    // frame. Draw into it, or copyTo() it; assigning another Mat to it would leave the frame
    // behind, unchanged.
    cv::Mat image(frame->height, frame->width, CV_8UC3, frame->data.data(), frame->stride);

    // Your work goes here. This writes the node's name in the chosen corner.
    const std::string& text = node.id();
    double scale = frame->height / 720.0;
    int thickness = std::max(1, static_cast<int>(2 * scale));
    int baseline = 0;
    cv::Size size = cv::getTextSize(text, cv::FONT_HERSHEY_SIMPLEX, scale, thickness, &baseline);
    int margin = static_cast<int>(20 * scale) + 2;
    int x = corner.ends_with("left") ? margin : frame->width - margin - size.width;
    int y = corner.starts_with("top") ? margin + size.height : frame->height - margin - baseline;
    cv::putText(image, text, {x, y}, cv::FONT_HERSHEY_SIMPLEX, scale, cv::Scalar(255, 255, 255),
                thickness, cv::LINE_AA);

    // Publishes the frame on the output's stream. Frames are timed by when write() is called,
    // so an analytic that writes each frame as it is read keeps the input's pace.
    output.write(*frame);
  }
}
