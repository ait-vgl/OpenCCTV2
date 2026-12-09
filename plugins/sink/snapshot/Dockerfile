# opencctv/snapshot: saves a JPEG from its input every few seconds.
#
#   docker build -t opencctv/sdk-cpp sdk/cpp     # once, from the repository root
#   docker build -t opencctv/snapshot:0.1.0 plugins/sink/snapshot

# Build in the SDK image, which has the compiler, the SDK and libjpeg-turbo.
FROM opencctv/sdk-cpp AS build
COPY . /src
RUN cmake -S /src -B /build -G Ninja -DCMAKE_COMPILE_WARNING_AS_ERROR=ON \
 && cmake --build /build \
 && cmake --install /build --prefix /out

# Run in a small image that holds only the libraries the binary needs. It uses no OpenCV.
FROM debian:trixie-slim
RUN apt-get update \
 && apt-get install -y --no-install-recommends libavcodec61 libavformat61 libswscale8 libturbojpeg0 \
 && rm -rf /var/lib/apt/lists/*
COPY --from=build /out/bin/snapshot /usr/local/bin/snapshot
# An unprivileged user by default. To write into a folder mounted from the host, run it as
# the folder's owner: docker run --user "$(id -u):$(id -g)" ...
USER nobody
# Exec form, so the plugin itself gets SIGTERM when it is stopped.
ENTRYPOINT ["/usr/local/bin/snapshot"]
