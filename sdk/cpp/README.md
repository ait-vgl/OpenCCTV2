# sdk/cpp

`libopencctv`, the C++ library every C++ plugin is built on. It reads the [plugin contract](../../docs/plugin-contract.md) so plugin code doesn't have to.

```cpp
#include <opencctv/node.hpp>

#include <chrono>
#include <thread>

int main() {
  opencctv::Node node;  // reads the environment; exits with code 2 if it's wrong
  int width = node.config().at("width").get<int>();
  int height = node.config().at("height").get<int>();
  auto next = std::chrono::steady_clock::now();
  while (true) {
    opencctv::Frame frame(width, height);
    // ...draw into frame.data...
    node.output("video").write(frame);  // encodes and publishes
    next += std::chrono::milliseconds(40);  // 25 frames a second: write at the pace to play
    std::this_thread::sleep_until(next);
  }
}
```

| Header | Gives you |
|---|---|
| [`opencctv/node.hpp`](include/opencctv/node.hpp) | `Node`: the node's id, its settings (`config()`, an `nlohmann::json` object) and the stream URL of each port |
| [`opencctv/frame.hpp`](include/opencctv/frame.hpp) | `Frame`: one video frame as BGR pixels, with its size, row stride and timestamp |
| [`opencctv/output.hpp`](include/opencctv/output.hpp) | `Output`: publishes frames as a live H.264 stream, and reconnects if the media server goes away |

Reading video streams arrives next ([#6](https://github.com/ait-vgl/OpenCCTV2/issues/6)). The image holds no OpenCV: the first plugin that draws adds it ([#7](https://github.com/ait-vgl/OpenCCTV2/issues/7)).

Video is encoded and carried by FFmpeg's libraries, following [decision 0001](../../docs/decisions/0001-video-loop.md): H.264 constrained baseline, zero-latency, a keyframe every 2 seconds. Plugins never call FFmpeg themselves. The SDK turns FFmpeg's own log lines off and prints what matters once, as `opencctv: ...` lines on stderr.

## Build and test

The SDK is built in Docker, so the only thing you need is Docker. From the repository root:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

This builds the library, runs its tests, and installs it into the image `opencctv/sdk-cpp`. Plugins compile in that image. If a test fails, the build fails.

To build on your own machine instead, install CMake ≥ 3.25, a C++20 compiler, pkg-config, nlohmann-json 3, FFmpeg 7 with libx264, and GoogleTest (on Debian 13: `cmake g++ ninja-build pkgconf nlohmann-json3-dev libavcodec-dev libavformat-dev libavutil-dev libswscale-dev libgtest-dev`), then:

```bash
cmake -S sdk/cpp -B build/sdk -G Ninja
cmake --build build/sdk
ctest --test-dir build/sdk --output-on-failure
```

## Using it from a plugin

In the `opencctv/sdk-cpp` image the SDK is installed, so a plugin's `CMakeLists.txt` only needs:

```cmake
find_package(opencctv 0.1 REQUIRED)
target_link_libraries(my-plugin PRIVATE opencctv::opencctv)
```

The plugin binary links FFmpeg's shared libraries, so the runtime image it is copied into needs them too. On `debian:trixie-slim`:

```dockerfile
RUN apt-get update \
 && apt-get install -y --no-install-recommends libavcodec61 libavformat61 libswscale8 \
 && rm -rf /var/lib/apt/lists/*
```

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
