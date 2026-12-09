# sdk/cpp

`libopencctv`, the C++ library every C++ plugin is built on. It reads the [plugin contract](../../docs/plugin-contract.md) so plugin code doesn't have to.

An analytic reads frames, works on them and publishes the result:

```cpp
#include <opencctv/node.hpp>

int main() {
  opencctv::Node node;  // reads the environment; exits with code 2 if it's wrong
  int min_area = node.setting<int>("min_area");
  while (auto frame = node.input("video").read()) {  // ends when the plugin is stopped
    // ...find moving regions bigger than min_area, draw boxes on frame->data...
    node.output("video").write(*frame);
  }
}
```

A source has no input. It makes frames at its own pace, until it is asked to stop:

```cpp
#include <opencctv/node.hpp>

#include <chrono>
#include <thread>

int main() {
  opencctv::Node node;
  int width = node.setting<int>("width");
  int height = node.setting<int>("height");
  auto next = std::chrono::steady_clock::now();
  while (!opencctv::stop_requested()) {
    opencctv::Frame frame(width, height);
    // ...draw into frame.data...
    node.output("video").write(frame);
    next += std::chrono::milliseconds(40);  // 25 frames a second: write at the pace to play
    std::this_thread::sleep_until(next);
  }
}
```

| Header | Gives you |
|---|---|
| [`opencctv/node.hpp`](include/opencctv/node.hpp) | `Node`: the node's id, its settings (`setting<T>()` for one, `config()` for all as an `nlohmann::json` object) and its ports; `stop_requested()` |
| [`opencctv/frame.hpp`](include/opencctv/frame.hpp) | `Frame`: one video frame as BGR pixels, with its size, row stride and timestamp |
| [`opencctv/input.hpp`](include/opencctv/input.hpp) | `Input`: reads a live stream as frames, starting at live, and reconnects when the stream is lost |
| [`opencctv/output.hpp`](include/opencctv/output.hpp) | `Output`: publishes frames as a live H.264 stream, and reconnects if the media server goes away |

The SDK doesn't use OpenCV, but the `opencctv/sdk-cpp` image has it (4.10), for plugins that draw or analyse frames; a `Frame` wraps as a `cv::Mat` without copying (see [`frame.hpp`](include/opencctv/frame.hpp)). It also has libjpeg-turbo, for plugins that save JPEGs. To start a plugin, copy the [template](../../templates/README.md); each kind of plugin also has a complete example: [test-pattern](../../plugins/source/test-pattern), [motion](../../plugins/analytic/motion) and [snapshot](../../plugins/sink/snapshot).

Video is encoded, decoded and carried by FFmpeg's libraries, following [decision 0001](../../docs/decisions/0001-video-loop.md): H.264 constrained baseline, zero-latency, a keyframe every 2 seconds, and readers that start at live. Plugins never call FFmpeg themselves. The SDK turns FFmpeg's own log lines off and prints what matters once, as `opencctv: ...` lines on stderr.

## Build and test

The SDK is built in Docker, so the only thing you need is Docker. From the repository root:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

This builds the library, runs its unit tests, and installs it into the image `opencctv/sdk-cpp`. Plugins compile in that image. If a test fails, the build fails.

To build on your own machine instead, install CMake ≥ 3.25, a C++20 compiler, pkg-config, nlohmann-json 3, FFmpeg 7 with libx264, and GoogleTest (on Debian 13: `cmake g++ ninja-build pkgconf nlohmann-json3-dev libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libgtest-dev`), then:

```bash
cmake -S sdk/cpp -B build/sdk -G Ninja
cmake --build build/sdk
ctest --test-dir build/sdk --output-on-failure
```

### Integration tests

The integration tests publish and read video through a real MediaMTX, including restarts and a server that freezes. They skip unless `OPENCCTV_TEST_MEDIAMTX` says where MediaMTX is. CI runs them; to run them yourself, from the repository root:

```bash
docker run -d --name mediamtx -p 8554:8554 bluenviron/mediamtx:1.22.1
```

```bash
docker run --rm --network host --env OPENCCTV_TEST_MEDIAMTX=localhost:8554 --volume "$PWD/sdk/cpp:/src:ro" opencctv/sdk-cpp sh -c 'cmake -S /src -B /tmp/build -G Ninja && cmake --build /tmp/build && ctest --test-dir /tmp/build --output-on-failure --label-regex integration'
```

They take about a minute. `--network host` is for Linux; with Docker Desktop, leave it out and use `OPENCCTV_TEST_MEDIAMTX=host.docker.internal:8554`.

## Using it from a plugin

In the `opencctv/sdk-cpp` image the SDK is installed, so a plugin's `CMakeLists.txt` only needs:

```cmake
find_package(opencctv 0.1 REQUIRED)
target_link_libraries(my-plugin PRIVATE opencctv::opencctv)
```

The plugin binary links FFmpeg's shared libraries, and OpenCV's if it uses them, so the runtime image it is copied into needs them too. On `debian:trixie-slim`:

```dockerfile
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      libavcodec61 libavformat61 libswscale8 libopencv-core410 libopencv-imgproc410 \
 && rm -rf /var/lib/apt/lists/*
```

That is enough for OpenCV's `core` and `imgproc` modules. A plugin that uses others adds their packages, such as `libopencv-video410` for `video`; one that uses no OpenCV leaves them out, which saves about 300 MB. Beware `libopencv-imgcodecs410`, which `cv::imwrite()` needs: it brings in GDAL and makes the image about 900 MB. To save JPEGs, use libjpeg-turbo, as [snapshot](../../plugins/sink/snapshot) does; its package is `libturbojpeg0`.

## Layout

```
sdk/cpp/
├── include/opencctv/   public headers: what plugins include
├── src/                the library's code, and internal headers (FFmpeg stays in here)
├── tests/              GoogleTest unit tests
├── cmake/              the find_package config template
├── CMakeLists.txt
└── Dockerfile          the opencctv/sdk-cpp image
```

## Conventions

- C++20, `namespace opencctv`.
- Types are `PascalCase`; functions and variables are `snake_case`; private members end in `_`.
- Formatting follows the repository's [`.clang-format`](../../.clang-format) (Google style, 100 columns). CI checks it with clang-format 20; to format your changes, from the repository root:

  ```bash
  git ls-files '*.cpp' '*.hpp' | xargs -r uvx clang-format@20.1.8 -i
  ```

- Errors in what the plugin was given are `opencctv::ContractError`. Through `Node()`, they stop the plugin with exit code 2. Tests use `Node::from(variables)`, which throws instead.
- A frame `Output` can't encode is a bug in the plugin: `std::invalid_argument`. A media server that can't be reached is not: the SDK logs it and keeps retrying.
- FFmpeg types never appear in public headers. Internal headers live in `src/`; unit tests may include them.
- Warnings are errors in the Docker build and in CI (`CMAKE_COMPILE_WARNING_AS_ERROR`), but not in a plain local build.
