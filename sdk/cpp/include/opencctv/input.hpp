#pragma once

#include <memory>
#include <optional>
#include <string>

#include "opencctv/frame.hpp"

namespace opencctv {

// Reads video from one input port's stream: a live stream on the media server comes in,
// BGR frames come out. Get one from Node::input("video").
//
//   while (auto frame = node.input("video").read()) { ... }
//
// The stream opens on the first read(), and each connection starts at live, with no backlog
// of old frames. After that, read() returns every frame in order, so call it at least as
// often as frames come: a plugin that takes longer per frame than the stream's frame time
// falls further and further behind. A plugin that only needs a frame now and then, such as
// one that saves a snapshot every few seconds, still reads every frame and skips the ones it
// doesn't need.
//
// If the stream isn't there yet, goes away or sends nothing for 5 seconds, read() reconnects
// on its own, waiting 250 ms, then 500 ms, then a second between attempts, so a plugin can start
// before its upstream plugin and keeps running through restarts. After a reconnect, frames may have
// a different size.
//
// Use an Input from one thread at a time. A moved-from Input can't be used.
class Input {
 public:
  // url is the port's stream URL, e.g. rtsp://mediamtx:8554/demo/cam1/video.
  // Nothing connects until the first read().
  explicit Input(std::string url);
  ~Input();

  Input(Input&&) noexcept;
  Input& operator=(Input&&) noexcept;
  Input(const Input&) = delete;
  Input& operator=(const Input&) = delete;

  // Waits for the next frame and returns it. Its pts_us comes from the stream: it restarts
  // after a reconnect and isn't wall-clock time, so don't time things by it. Returns
  // std::nullopt only once the plugin is asked to stop (see stop_requested() in node.hpp), so
  // a plugin's loop ends and it can exit cleanly. Throws std::runtime_error if FFmpeg itself
  // fails, e.g. the stream's codec can't be decoded. Network trouble never throws.
  std::optional<Frame> read();

  const std::string& url() const;

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace opencctv
