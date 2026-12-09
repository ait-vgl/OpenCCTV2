// snapshot: saves a JPEG from its input every few seconds.
//
// It reads video on its "video" input and saves one frame every `every_s` seconds into the
// folder `dir`, as <node>-<YYYYmmdd-HHMMSS>.jpg (UTC). It needs no OpenCV: frames are encoded
// with libjpeg-turbo.

#include <turbojpeg.h>

#include <cerrno>
#include <chrono>
#include <cstring>
#include <exception>
#include <filesystem>
#include <format>
#include <fstream>
#include <iostream>
#include <opencctv/node.hpp>
#include <stdexcept>
#include <string>

namespace {

// Encodes BGR frames as JPEG, with libjpeg-turbo's TurboJPEG API.
class JpegEncoder {
 public:
  JpegEncoder() : handle_(tjInitCompress()) {
    if (handle_ == nullptr) throw std::runtime_error("can't start libjpeg-turbo");
  }
  ~JpegEncoder() { tjDestroy(handle_); }
  JpegEncoder(const JpegEncoder&) = delete;
  JpegEncoder& operator=(const JpegEncoder&) = delete;

  // The JPEG file's bytes.
  std::string encode(const opencctv::Frame& frame) {
    unsigned char* jpeg = nullptr;  // libjpeg-turbo allocates it
    unsigned long size = 0;
    if (tjCompress2(handle_, frame.data.data(), frame.width, frame.stride, frame.height, TJPF_BGR,
                    &jpeg, &size, TJSAMP_420, kQuality, 0) != 0) {
      tjFree(jpeg);
      throw std::runtime_error(std::string("can't encode a JPEG: ") + tjGetErrorStr2(handle_));
    }
    std::string bytes(reinterpret_cast<char*>(jpeg), size);
    tjFree(jpeg);
    return bytes;
  }

 private:
  static constexpr int kQuality = 90;  // 1 to 100
  tjhandle handle_;
};

// Writes bytes to path, all or nothing: they go into a hidden temporary file first, which is
// then renamed, so something watching the folder never sees half a file. Returns an error
// message, or "" when it worked.
std::string save(const std::filesystem::path& path, const std::string& bytes) {
  std::error_code error;
  std::filesystem::create_directories(path.parent_path(), error);  // as for running by hand
  if (error) return error.message();

  auto temporary = path.parent_path() / ("." + path.filename().string() + ".tmp");
  std::ofstream file(temporary, std::ios::binary);
  if (!file) return std::strerror(errno);
  file.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
  file.close();  // some network folders report a full disk only here
  if (!file) {
    std::string problem = std::strerror(errno);
    std::filesystem::remove(temporary, error);
    return problem;
  }
  std::filesystem::rename(temporary, path, error);
  if (error) {
    std::string problem = error.message();
    std::filesystem::remove(temporary, error);
    return problem;
  }
  return "";
}

}  // namespace

int main() {
  opencctv::Node node;  // reads the environment; exits with code 2 if it's wrong
  double every_s = node.config().at("every_s").get<double>();
  std::filesystem::path dir = node.config().at("dir").get<std::string>();
  opencctv::Input& input = node.input("video");
  JpegEncoder encoder;

  // Every frame is read, even the ones not saved: read() returns frames in order, so a plugin
  // that slept between reads would save frames from further and further in the past.
  //
  // Snapshots are due at whole multiples of every_s on the clock (with 5: at :00, :05, :10 and
  // so on), and the first frame of each turn is saved. Two never share a second, so they never
  // share a file name.
  long long last_turn = -1;
  std::chrono::sys_seconds last_second{};
  bool first = true;
  bool failing = false;  // whether the last save failed: each run of failures is logged once
  while (auto frame = input.read()) {  // ends when the plugin is asked to stop
    auto now = std::chrono::system_clock::now();
    auto turn = static_cast<long long>(
        std::chrono::duration<double>(now.time_since_epoch()).count() / every_s);
    auto second = std::chrono::floor<std::chrono::seconds>(now);
    if (turn == last_turn || second == last_second) continue;
    last_turn = turn;
    last_second = second;

    auto path = dir / std::format("{}-{:%Y%m%d-%H%M%S}.jpg", node.id(), second);
    std::string problem;
    try {
      problem = save(path, encoder.encode(*frame));
    } catch (const std::exception& error) {
      problem = error.what();
    }
    if (problem.empty() && (failing || first)) {
      std::cerr << "snapshot: saving to " << dir.string() << ", every " << every_s << " s\n";
    } else if (!problem.empty() && !failing) {
      std::cerr << "snapshot: can't save " << path.string() << " (" << problem
                << "); will keep trying\n";
    }
    failing = !problem.empty();
    first = false;
  }
}
