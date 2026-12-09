# motion

An analytic that draws a red box around each moving region in the video. It reads video on its input, learns what the still background looks like, and boxes whatever differs from it. The video, boxes and all, goes out on its output.

It is also the example of an analytic plugin: [`main.cpp`](main.cpp) is one short file on the [C++ SDK](../../../sdk/cpp/README.md) and OpenCV.

## Ports

| Port | Direction | Type |
|---|---|---|
| `video` | input | `video` |
| `video` | output | `video` |

## Settings

| Setting | Default | Allowed | What it does |
|---|---|---|---|
| `min_area` | `500` | 1 or more | The smallest moving region that gets a box, in pixels of the input video (measured on the shrunk copy, so roughly). Raise it to ignore small things, such as leaves or noise. |
| `history` | `500` | 10 or more | How many recent frames the background is learned from. Something that stops moving becomes part of the background, and loses its box, after about a tenth of this: 50 frames, or 2 seconds at 25 fps, at the default. Raise it to keep boxing things that stop for longer. |

## How it works

For each frame, it:

1. shrinks a copy to at most 640 pixels on its longer side, which is plenty to see motion and much cheaper;
2. compares the copy with the background it has learned, using OpenCV's MOG2 background subtractor, which also learns from the frame;
3. keeps the pixels that changed, ignoring shadows, drops specks of noise and closes small gaps, so the pieces of each object join up;
4. draws a box, on the full-size frame, around each region of at least `min_area` pixels.

The output has the same size and frame rate as the input. For 720p at 25 fps it uses about 0.4 of a CPU core, most of it to decode and encode the video. Its own work takes about 4 ms a frame; going through the media server a second time adds more, about 46 ms in all in [decision 0001](../../../docs/decisions/0001-video-loop.md)'s measurements.

Like any background subtraction, it has limits on real cameras:

- A sudden change of light, such as a camera's auto-exposure or its switch to infrared at night, boxes most of the picture until the model catches up.
- Something dark moving over a similar, lighter background, such as a dark car on a grey road, can be taken for a shadow and left without a box.
- Things that move back and forth in one place, such as leaves or a flag, become part of the background after a while.

## Build

From the repository root, build the SDK image once, then the plugin:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

```bash
docker build -t opencctv/motion:0.1.0 plugins/analytic/motion
```

## Run it by hand

`opencctv deploy` ([#13](https://github.com/ait-vgl/OpenCCTV2/issues/13)) will start plugins for you. Until then, you can start them yourself with the [environment](../../../docs/plugin-contract.md#the-environment) the CLI would give them. On Linux, start MediaMTX and a [test-pattern](../../source/test-pattern) camera as that plugin's README shows, with its output at `rtsp://localhost:8554/try/cam1/video`. Then:

```bash
docker run --rm --network host \
  --env OPENCCTV_NODE=motion1 \
  --env OPENCCTV_CONFIG='{"min_area": 500, "history": 500}' \
  --env OPENCCTV_IN_VIDEO=rtsp://localhost:8554/try/cam1/video \
  --env OPENCCTV_OUT_VIDEO=rtsp://localhost:8554/try/motion1/video \
  opencctv/motion:0.1.0
```

Open http://localhost:8889/try/motion1/video to watch the boxes. `OPENCCTV_CONFIG` must give both settings, as the CLI will. If one is missing, the plugin stops with exit code 2 and names it. Press Ctrl+C to stop the plugin; it exits with code 0.
