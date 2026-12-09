# opencctv/motion: draws boxes around moving regions.
#
#   docker build -t opencctv/sdk-cpp sdk/cpp     # once, from the repository root
#   docker build -t opencctv/motion:0.1.0 plugins/analytic/motion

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
      libavcodec61 libavformat61 libswscale8 \
      libopencv-core410 libopencv-imgproc410 libopencv-video410 \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /out/bin/motion /usr/local/bin/motion
# It needs no files, so it runs as an unprivileged user.
USER nobody
# Exec form, so the plugin itself gets SIGTERM when it is stopped.
ENTRYPOINT ["/usr/local/bin/motion"]
