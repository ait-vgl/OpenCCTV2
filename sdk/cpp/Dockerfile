# opencctv/sdk-cpp: the image C++ plugins are built in.
# It holds a C++ toolchain, the SDK's dependencies, OpenCV for plugins that draw or analyse
# frames, libjpeg-turbo for plugins that save JPEGs, and libopencctv itself, built, tested and
# installed under /usr/local. A plugin's Dockerfile compiles in this image, then copies its
# binary into a small runtime image.
#
#   docker build -t opencctv/sdk-cpp sdk/cpp
FROM debian:trixie-slim

RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      cmake \
      g++ \
      libavcodec-dev \
      libavformat-dev \
      libavutil-dev \
      libgtest-dev \
      libopencv-dev \
      libswscale-dev \
      libturbojpeg0-dev \
      ninja-build \
      nlohmann-json3-dev \
      pkgconf \
 && rm -rf /var/lib/apt/lists/*

COPY . /src/sdk-cpp
# Warnings are errors here and in CI, but not by default, so a newer compiler on your own
# machine can't stop you building.
RUN cmake -S /src/sdk-cpp -B /tmp/build -G Ninja -DCMAKE_BUILD_TYPE=Release \
      -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
 && cmake --build /tmp/build \
 && ctest --test-dir /tmp/build --output-on-failure --label-exclude integration \
 && cmake --install /tmp/build \
 && rm -rf /tmp/build /src/sdk-cpp
