#pragma once

#include <memory>
#include <string>

#include "opencctv/frame.hpp"

namespace opencctv {

// Publishes video to one output port's stream: frames go in, a live H.264 stream comes out on
// the media server, ready to watch in a browser. Get one from Node::output("video").
//
// The stream opens on the first frame, at that frame's size. A frame of another size restarts
// the stream at the new size, and viewers reconnect to see it. If the media server goes away
// or stops answering, frames are dropped while write() reconnects, after 250 ms, then 500 ms,
// then every second, so a plugin keeps running through a media-server restart. A write() that
// tries to connect, or finds the server not answering, can take up to 2 seconds, and one that
// restarts the stream up to 4; otherwise it returns as soon as the frame is sent.
//
// Frames are timed by when write() is called, so call it at the pace frames should play.
// frame.pts_us is not used.
//
// Use an Output from one thread at a time. A moved-from Output can't be used.
class Output {
 public:
  // url is the port's stream URL, e.g. rtsp://mediamtx:8554/demo/cam1/video.
  // Nothing connects until the first write().
  explicit Output(std::string url);
  ~Output();

  Output(Output&&) noexcept;
  Output& operator=(Output&&) noexcept;
  Output(const Output&) = delete;
  Output& operator=(const Output&) = delete;

  // Publishes one frame. Throws std::invalid_argument if the frame can't be encoded: its width
  // or height is odd, or data is too small. The stream is then left as it was. Throws
  // std::runtime_error if FFmpeg itself fails, e.g. it was built without libx264. Network
  // trouble never throws.
  void write(const Frame& frame);

  const std::string& url() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace opencctv
