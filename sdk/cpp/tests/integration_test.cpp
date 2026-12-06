// Publishing and reading through a real MediaMTX.
//
// These tests run only when OPENCCTV_TEST_MEDIAMTX names a MediaMTX's RTSP address, such as
// localhost:8554; see the SDK's README. Each test uses its own stream, /test/<name>/video.
//
// Frames carry their number, painted as two grey squares, so a reader can tell which frame it
// got and how far behind live it is.

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>
#include <vector>

#include "opencctv/input.hpp"
#include "opencctv/output.hpp"
#include "tcp_servers.hpp"

namespace opencctv {
namespace {

using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

constexpr auto kFrameTime = 40ms;  // 25 frames a second
constexpr int kNumbers = 256;      // frame numbers wrap around after this
constexpr int kLive = 5;           // a frame at most this many behind the latest is live

// Paints n (mod 256) as two grey squares, one per hex digit. The grey levels are 16 apart,
// so the encoder's small errors can't turn one digit into another.
void paint_number(Frame& frame, int n) {
  int digits[] = {n % 16, n / 16 % 16};
  for (int square = 0; square < 2; ++square) {
    auto grey = static_cast<std::uint8_t>(digits[square] * 16 + 8);
    for (int y = 32; y < 96; ++y) {
      for (int x = 32 + square * 96; x < 96 + square * 96; ++x) {
        std::uint8_t* pixel = &frame.data[y * frame.stride + x * 3];
        pixel[0] = pixel[1] = pixel[2] = grey;
      }
    }
  }
}

// Reads back the number paint_number() painted, from the middle of each square.
int read_number(const Frame& frame) {
  int number = 0;
  for (int square = 1; square >= 0; --square) {
    int sum = 0;
    for (int y = 48; y < 80; ++y) {
      for (int x = 48 + square * 96; x < 80 + square * 96; ++x) {
        sum += frame.data[y * frame.stride + x * 3 + 1];
      }
    }
    number = number * 16 + std::clamp(sum / (32 * 32) / 16, 0, 15);
  }
  return number;
}

// How many frames a frame is behind the latest one published.
int frames_behind(int latest, const Frame& frame) {
  return ((latest - read_number(frame)) % kNumbers + kNumbers) % kNumbers;
}

// Publishes numbered frames at 25 frames a second from its own thread, as a source plugin
// would, until it is destroyed. Noisy frames make a high bit rate, like busy real video.
class Publisher {
 public:
  Publisher(std::string url, int first_number, bool noisy = false)
      : url_(std::move(url)), noisy_(noisy), thread_([this, first_number] { run(first_number); }) {}

  ~Publisher() {
    stop_ = true;
    thread_.join();
  }

  int latest() const { return latest_; }  // the number of the frame written last
  Clock::duration longest_write() const { return Clock::duration(longest_write_); }

 private:
  void run(int number) {
    Output output(url_);
    auto next = Clock::now();
    std::uint32_t seed = 1;
    for (; !stop_; ++number) {
      Frame frame(noisy_ ? 640 : 320, noisy_ ? 480 : 240);
      if (noisy_) {
        for (auto& byte : frame.data) byte = static_cast<std::uint8_t>((seed *= 1103515245u) >> 24);
      }
      paint_number(frame, number);
      auto start = Clock::now();
      output.write(frame);
      longest_write_ = std::max(longest_write_.load(), (Clock::now() - start).count());
      latest_ = number % kNumbers;
      next += kFrameTime;
      std::this_thread::sleep_until(next);
    }
  }

  std::string url_;
  bool noisy_;
  std::atomic<int> latest_ = -1;
  std::atomic<Clock::rep> longest_write_ = 0;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

// Reads frames from its own thread, as a plugin would, noting when each came and how far
// behind live it was. Destroy it while frames still flow: its last read() must return.
class Reader {
 public:
  Reader(std::string url, const Publisher& publisher)
      : input_(std::move(url)), publisher_(publisher), thread_([this] { run(); }) {}

  ~Reader() {
    stop_ = true;
    thread_.join();
  }

  // How far behind live the first frame read after since was; nothing if none came within
  // timeout.
  std::optional<int> first_after(Clock::time_point since, Clock::duration timeout) {
    return wait(since, timeout, [](int) { return true; });
  }

  // How far behind live the first live frame read after since was; nothing if none came
  // within timeout.
  std::optional<int> live_after(Clock::time_point since, Clock::duration timeout) {
    return wait(since, timeout, [](int behind) { return behind <= kLive; });
  }

 private:
  struct Read {
    Clock::time_point when;
    int behind;
  };

  void run() {
    while (!stop_) {
      auto frame = input_.read();
      if (!frame) return;
      std::lock_guard lock(mutex_);
      reads_.push_back({Clock::now(), frames_behind(publisher_.latest(), *frame)});
    }
  }

  template <typename Wanted>
  std::optional<int> wait(Clock::time_point since, Clock::duration timeout, Wanted wanted) {
    for (auto end = Clock::now() + timeout; Clock::now() < end;) {
      {
        std::lock_guard lock(mutex_);
        for (const auto& read : reads_) {
          if (read.when >= since && wanted(read.behind)) return read.behind;
        }
      }
      std::this_thread::sleep_for(20ms);
    }
    return std::nullopt;
  }

  Input input_;
  const Publisher& publisher_;
  std::mutex mutex_;
  std::vector<Read> reads_;
  std::atomic<bool> stop_ = false;
  std::thread thread_;
};

// Ends the test program if a test runs too long. read() waits for as long as it takes, so a
// broken test could otherwise hang until ctest's timeout, with no clue why.
class Watchdog {
 public:
  explicit Watchdog(Clock::duration limit)
      : test_(::testing::UnitTest::GetInstance()->current_test_info()->name()),
        thread_([this, limit] { watch(limit); }) {}

  ~Watchdog() {
    {
      std::lock_guard lock(mutex_);
      done_ = true;
    }
    finished_.notify_all();
    thread_.join();
  }

 private:
  void watch(Clock::duration limit) {
    std::unique_lock lock(mutex_);
    if (finished_.wait_for(lock, limit, [this] { return done_; })) return;
    std::fprintf(
        stderr, "%s is still running after %lld s: stopping the tests\n", test_.c_str(),
        static_cast<long long>(std::chrono::duration_cast<std::chrono::seconds>(limit).count()));
    std::fflush(stderr);
    std::_Exit(1);
  }

  std::string test_;
  std::mutex mutex_;
  std::condition_variable finished_;
  bool done_ = false;
  std::thread thread_;
};

class Integration : public ::testing::Test {
 protected:
  void SetUp() override {
    const char* address = std::getenv("OPENCCTV_TEST_MEDIAMTX");
    if (address == nullptr || *address == '\0') {
      GTEST_SKIP() << "OPENCCTV_TEST_MEDIAMTX is not set";
    }
    watchdog_.emplace(60s);
    std::string text = address;
    auto colon = text.rfind(':');
    host_ = text.substr(0, colon);
    port_ = std::stoi(text.substr(colon + 1));
  }

  // The URL of a stream on MediaMTX, or through a proxy in front of it.
  std::string url(const std::string& name) const { return url(name, host_, port_); }
  std::string url(const std::string& name, const std::string& host, int port) const {
    return "rtsp://" + host + ":" + std::to_string(port) + "/test/" + name + "/video";
  }

  std::string host_;
  int port_ = 0;
  std::optional<Watchdog> watchdog_;
};

TEST_F(Integration, ReadsWhatWasPublished) {
  Publisher publisher(url("round-trip"), 0);
  Input input(url("round-trip"));
  int previous = -1;
  for (int i = 0; i < 50; ++i) {
    auto frame = input.read();
    ASSERT_TRUE(frame);
    EXPECT_EQ(frame->width, 320);
    EXPECT_EQ(frame->height, 240);
    int number = read_number(*frame);
    if (previous >= 0) {
      EXPECT_EQ(number, (previous + 1) % kNumbers) << "frames in order";
    }
    previous = number;
  }
}

TEST_F(Integration, StartsAtLive) {
  Publisher publisher(url("live"), 0);
  std::this_thread::sleep_for(3s);  // time enough for a backlog, if anything kept one
  Input input(url("live"));
  for (int i = 0; i < 25; ++i) {
    auto frame = input.read();
    ASSERT_TRUE(frame);
    EXPECT_LE(frames_behind(publisher.latest(), *frame), kLive) << "frame " << i;
  }
}

TEST_F(Integration, WaitsForThePublisher) {
  Input input(url("late"));
  std::atomic<bool> read = false;
  std::thread reader([&] { read = input.read().has_value(); });
  std::this_thread::sleep_for(2s);
  EXPECT_FALSE(read) << "read() returned before there was a stream";
  Publisher publisher(url("late"), 0);
  reader.join();
  EXPECT_TRUE(read);
}

TEST_F(Integration, ResumesAfterThePublisherRestarts) {
  Input input(url("restart"));
  {
    Publisher first(url("restart"), 0);
    for (int i = 0; i < 25; ++i) ASSERT_TRUE(input.read());
  }  // the first publisher stops
  std::this_thread::sleep_for(1s);
  Publisher second(url("restart"), 128);  // its frames are numbered from 128
  auto start = Clock::now();
  bool resumed = false;
  while (!resumed && Clock::now() - start < 8s) {
    auto frame = input.read();
    ASSERT_TRUE(frame);
    if (read_number(*frame) >= 128) {
      EXPECT_LE(frames_behind(second.latest(), *frame), kLive);
      resumed = true;
    }
  }
  EXPECT_TRUE(resumed) << "no frame from the second publisher within 8 s";
}

TEST_F(Integration, FollowsASizeChange) {
  std::atomic<bool> larger = false;  // whether to publish 640x480 rather than 320x240
  std::atomic<bool> stop = false;
  std::jthread publisher([&] {  // joins when the test ends, even through a failed ASSERT
    Output output(url("resize"));
    for (auto next = Clock::now(); !stop; next += kFrameTime) {
      bool large = larger;
      output.write(Frame(large ? 640 : 320, large ? 480 : 240));
      std::this_thread::sleep_until(next + kFrameTime);
    }
  });
  Input input(url("resize"));
  auto first = input.read();
  ASSERT_TRUE(first);
  EXPECT_EQ(first->width, 320);

  larger = true;
  bool resized = false;
  auto start = Clock::now();
  while (!resized && Clock::now() - start < 10s) {
    auto frame = input.read();
    ASSERT_TRUE(frame);
    resized = frame->width == 640 && frame->height == 480;
  }
  stop = true;
  EXPECT_TRUE(resized) << "no 640x480 frame within 10 s";
}

TEST_F(Integration, PublisherReconnectsAfterTheServerFreezes) {
  test::FreezableProxy proxy(host_, port_);
  Publisher publisher(url("frozen-publish", "127.0.0.1", proxy.port()), 0, /*noisy=*/true);
  Reader reader(url("frozen-publish"), publisher);
  ASSERT_TRUE(reader.live_after(Clock::now(), 10s)) << "never read the stream";

  ::testing::internal::CaptureStderr();  // to see what the publisher logs
  proxy.freeze();
  std::this_thread::sleep_for(6s);
  auto thawed = Clock::now();
  proxy.thaw();

  // A send ran into the 2 s deadline, the publisher dropped that connection and made a new
  // one, and the stream came back to live.
  EXPECT_TRUE(reader.live_after(thawed, 15s)) << "the stream never came back to live";
  std::string log = ::testing::internal::GetCapturedStderr();
  EXPECT_NE(log.find("lost the connection to rtsp://127.0.0.1:" + std::to_string(proxy.port()) +
                     "/test/frozen-publish/video (no answer in time)"),
            std::string::npos)
      << log;
  EXPECT_GE(publisher.longest_write(), 1900ms);
  EXPECT_LT(publisher.longest_write(), 3s);
}

TEST_F(Integration, ReaderReconnectsAfterTheServerFreezes) {
  test::FreezableProxy proxy(host_, port_);
  Publisher publisher(url("frozen-read"), 0);
  Reader reader(url("frozen-read", "127.0.0.1", proxy.port()), publisher);
  ASSERT_TRUE(reader.live_after(Clock::now(), 10s)) << "never read the stream";

  ::testing::internal::CaptureStderr();  // to see what the reader logs
  proxy.freeze();
  std::this_thread::sleep_for(7s);  // longer than read()'s 5 s deadline
  auto thawed = Clock::now();
  proxy.thaw();

  // The reader dropped the silent connection, and the first frame after the freeze comes from
  // a new one, at live: no backlog.
  auto behind = reader.first_after(thawed, 10s);
  std::string log = ::testing::internal::GetCapturedStderr();
  EXPECT_NE(log.find("lost rtsp://127.0.0.1:" + std::to_string(proxy.port()) +
                     "/test/frozen-read/video (no answer in time)"),
            std::string::npos)
      << log;
  ASSERT_TRUE(behind) << "reading never resumed";
  EXPECT_LE(*behind, kLive);
}

}  // namespace
}  // namespace opencctv
