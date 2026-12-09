// motion: draws boxes around moving regions.
//
// It reads video on its "video" input, learns what the still background looks like, and marks
// whatever differs from it: each moving region at least min_area pixels big gets a red box.
// The video, boxes and all, goes out on its "video" output.

#include <algorithm>
#include <cmath>
#include <opencctv/node.hpp>
#include <opencv2/core.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/video/background_segm.hpp>
#include <vector>

namespace {

// Finds the moving regions in a frame. It learns the background as it goes, with OpenCV's
// MOG2 model, from the last `history` frames. Something that stops moving becomes part of the
// background after about a tenth of that.
//
// It looks at a copy of the frame shrunk to at most kSize pixels on its longer side: motion
// shows just as well there, and it costs a fraction of the time.
class MotionFinder {
 public:
  MotionFinder(int history, int min_area)
      : background_(cv::createBackgroundSubtractorMOG2(history, /*varThreshold=*/16,
                                                       /*detectShadows=*/true)),
        min_area_(min_area) {}

  // Boxes around the moving regions in image, in image's pixels.
  std::vector<cv::Rect> find(const cv::Mat& image) {
    double shrink = std::min(1.0, static_cast<double>(kSize) / std::max(image.cols, image.rows));
    cv::resize(image, small_, {}, shrink, shrink, cv::INTER_AREA);
    bool first = small_.size() != learned_size_;  // MOG2 starts afresh on a new size
    learned_size_ = small_.size();

    background_->apply(small_, mask_);
    // A model's first frame only teaches it the background. (MOG2 can mark pure black pixels
    // as moving in it.)
    if (first) return {};

    // The mask is 255 where something moves, 127 where a shadow falls and 0 elsewhere. Keep
    // only the moving pixels, drop specks of noise, then close small gaps so that the pieces
    // of one object join up.
    cv::threshold(mask_, mask_, 200, 255, cv::THRESH_BINARY);
    cv::morphologyEx(mask_, mask_, cv::MORPH_OPEN, speck_);
    cv::morphologyEx(mask_, mask_, cv::MORPH_CLOSE, gap_);

    // From small_'s pixels back to image's.
    double x_scale = static_cast<double>(image.cols) / small_.cols;
    double y_scale = static_cast<double>(image.rows) / small_.rows;
    std::vector<std::vector<cv::Point>> outlines;
    cv::findContours(mask_, outlines, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
    std::vector<cv::Rect> boxes;
    for (const auto& outline : outlines) {
      if (cv::contourArea(outline) * x_scale * y_scale < min_area_) continue;
      cv::Rect box = cv::boundingRect(outline);
      boxes.emplace_back(cv::Point(static_cast<int>(box.x * x_scale),  // rounded outwards
                                   static_cast<int>(box.y * y_scale)),
                         cv::Point(static_cast<int>(std::ceil(box.br().x * x_scale)),
                                   static_cast<int>(std::ceil(box.br().y * y_scale))));
    }
    return boxes;
  }

 private:
  static constexpr int kSize = 640;

  cv::Ptr<cv::BackgroundSubtractorMOG2> background_;
  int min_area_;
  cv::Mat small_;          // the frame, shrunk
  cv::Size learned_size_;  // small_'s size in the last frame
  cv::Mat mask_;           // where small_ differs from the background
  const cv::Mat speck_ = cv::getStructuringElement(cv::MORPH_ELLIPSE, {3, 3});  // noise, smaller
  const cv::Mat gap_ = cv::getStructuringElement(cv::MORPH_ELLIPSE, {7, 7});    // gaps, narrower
};

}  // namespace

int main() {
  opencctv::Node node;  // reads the environment; exits with code 2 if it's wrong
  // Each frame's work is small (a few milliseconds), and OpenCV's thread pool spends far more
  // CPU sharing it out than it saves: 1.4 cores instead of 0.4 for 720p at 25 fps. A plugin
  // with heavy work per frame, such as a neural network, should leave this out.
  cv::setNumThreads(1);
  MotionFinder finder(node.config().at("history").get<int>(),
                      node.config().at("min_area").get<int>());
  opencctv::Input& input = node.input("video");
  opencctv::Output& output = node.output("video");

  while (auto frame = input.read()) {  // ends when the plugin is asked to stop
    // Drawing into image draws into the frame: they share pixels. Draw into it, or copyTo()
    // it; assigning another Mat to it would leave the frame behind, unchanged.
    cv::Mat image(frame->height, frame->width, CV_8UC3, frame->data.data(), frame->stride);
    int thickness = std::max(2, frame->height / 240);
    for (const cv::Rect& box : finder.find(image)) {
      cv::rectangle(image, box, cv::Scalar(0, 0, 255), thickness);  // BGR: red
    }
    output.write(*frame);
  }
}
