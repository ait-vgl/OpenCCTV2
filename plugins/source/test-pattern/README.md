# test-pattern

A simulated camera: a source plugin that needs no real camera. It publishes a live picture of three shapes moving over a dark grid, with the node's name at the top and the time (UTC, to the millisecond) at the bottom.

- The moving shapes give motion analytics something to find.
- The clock shows at a glance whether a stream is live, and how far behind it is.

It is also the example of a source plugin: [`main.cpp`](main.cpp) is one short file on the [C++ SDK](../../../sdk/cpp/README.md) and OpenCV.

## Ports

| Port | Direction | Type |
|---|---|---|
| `video` | output | `video` |

## Settings

| Setting | Default | Allowed | What it does |
|---|---|---|---|
| `width` | `1280` | even, 16 to 3840 | The picture's width, in pixels. |
| `height` | `720` | even, 16 to 2160 | The picture's height, in pixels. |
| `fps` | `25` | 1 to 60 | Frames a second. |

Frames are paced by the clock, `fps` a second; if the machine can't draw and encode that many, it sends as many as it can. Shapes move at the same speed whatever the frame rate. At the defaults it uses about 0.4 of a CPU core, mostly to encode the video.

## Build

From the repository root, build the SDK image once, then the plugin:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

```bash
docker build -t opencctv/test-pattern:0.1.0 plugins/source/test-pattern
```

The [`Dockerfile`](Dockerfile) compiles in `opencctv/sdk-cpp` and copies the binary into a `debian:trixie-slim` image that holds only the libraries it needs.

## Run it by hand

`opencctv deploy` ([#13](https://github.com/ait-vgl/OpenCCTV2/issues/13)) will start plugins for you. Until then, you can start one yourself with the [environment](../../../docs/plugin-contract.md#the-environment) the CLI would give it. `OPENCCTV_CONFIG` must give all three settings, as the CLI will, since the plugin doesn't fill in defaults itself. If one is missing, the plugin stops with exit code 2 and names it. On Linux:

```bash
docker run -d --name mediamtx --network host bluenviron/mediamtx:1.22.1
```

```bash
docker run --rm --network host \
  --env OPENCCTV_NODE=cam1 \
  --env OPENCCTV_CONFIG='{"width": 1280, "height": 720, "fps": 25}' \
  --env OPENCCTV_OUT_VIDEO=rtsp://localhost:8554/try/cam1/video \
  opencctv/test-pattern:0.1.0
```

Then open http://localhost:8889/try/cam1/video to watch it in a browser. Press Ctrl+C to stop the plugin; it exits with code 0.
