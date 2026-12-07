# opencctv/test-pattern: a simulated camera.
#
#   docker build -t opencctv/sdk-cpp sdk/cpp     # once, from the repository root
#   docker build -t opencctv/test-pattern:0.1.0 plugins/source/test-pattern

# Build in the SDK image, which has the compiler, the SDK and OpenCV.
FROM opencctv/sdk-cpp AS build
COPY . /src
RUN cmake -S /src -B /build -G Ninja -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
 && cmake --build /build \
 && cmake --install /build --prefix /out

# Run in a small image that holds only the libraries the binary needs.
FROM debian:trixie-slim
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      libavcodec61 libavformat61 libswscale8 libopencv-core410 libopencv-imgproc410 \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /out/bin/test-pattern /usr/local/bin/test-pattern
# It needs no files, so it runs as an unprivileged user.
USER nobody
# Exec form, so the plugin itself gets SIGTERM when it is stopped.
ENTRYPOINT ["/usr/local/bin/test-pattern"]
