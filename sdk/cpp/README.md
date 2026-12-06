# sdk/cpp

`libopencctv`, the C++ library every C++ plugin is built on. It reads the [plugin contract](../../docs/plugin-contract.md) so plugin code doesn't have to.

```cpp
#include <opencctv/node.hpp>

int main() {
  opencctv::Node node;  // reads the environment; exits with code 2 if it's wrong
  int min_area = node.config().at("min_area").get<int>();
  const std::string& input = node.input_url("video");
  // ...
}
```

| Header | Gives you |
|---|---|
| [`opencctv/node.hpp`](include/opencctv/node.hpp) | `Node`: the node's id, its settings (`config()`, an `nlohmann::json` object) and the stream URL of each port |
| [`opencctv/frame.hpp`](include/opencctv/frame.hpp) | `Frame`: one video frame as BGR pixels, with its size, row stride and timestamp |

Reading and writing video streams arrive next ([#5](https://github.com/ait-vgl/OpenCCTV2/issues/5), [#6](https://github.com/ait-vgl/OpenCCTV2/issues/6)). The image holds no OpenCV: the first plugin that draws adds it ([#7](https://github.com/ait-vgl/OpenCCTV2/issues/7)).

## Build and test

The SDK is built in Docker, so the only thing you need is Docker. From the repository root:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

This builds the library, runs its tests, and installs it into the image `opencctv/sdk-cpp`. Plugins compile in that image. If a test fails, the build fails.

To build on your own machine instead, install CMake ≥ 3.25, a C++20 compiler, nlohmann-json 3 and GoogleTest (on Debian or Ubuntu: `cmake g++ ninja-build nlohmann-json3-dev libgtest-dev`), then:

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

## Layout

```
sdk/cpp/
├── include/opencctv/   public headers: what plugins include
├── src/                the library's code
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
- Warnings are errors in the Docker build and in CI (`CMAKE_COMPILE_WARNING_AS_ERROR`), but not in a plain local build.
