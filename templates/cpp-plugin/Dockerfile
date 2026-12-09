# opencctv/my-plugin
#
#   docker build -t opencctv/sdk-cpp sdk/cpp     # once, from the repository root
#   docker build -t opencctv/my-plugin:0.1.0 .   # from this folder

# Build in the SDK image, which has the compiler, the SDK, OpenCV and libjpeg-turbo.
FROM opencctv/sdk-cpp AS build
COPY . /src
RUN cmake -S /src -B /build -G Ninja -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
 && cmake --build /build \
 && cmake --install /build --prefix /out

# Run in a small image that holds only the libraries the binary needs: FFmpeg's for the SDK,
# and one package per OpenCV module the plugin uses (see sdk/cpp/README.md).
FROM debian:trixie-slim
RUN apt-get update \
 && apt-get install -y --no-install-recommends \
      libavcodec61 libavformat61 libswscale8 libopencv-core410 libopencv-imgproc410 \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /out/bin/my-plugin /usr/local/bin/my-plugin
# An unprivileged user. opencctv deploy runs sinks as the user who deployed them instead, so
# they can write files (docs/plugin-contract.md, "Files").
USER nobody
# Exec form, so the plugin itself gets SIGTERM when it is stopped.
ENTRYPOINT ["/usr/local/bin/my-plugin"]
