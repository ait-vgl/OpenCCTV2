# snapshot

A sink that saves a JPEG from its input every few seconds. Point it at a camera or at an analytic's output, and you get a folder of pictures you can open without a browser.

It is also the example of a sink plugin: [`main.cpp`](main.cpp) is one short file on the [C++ SDK](../../../sdk/cpp/README.md). It uses no OpenCV: it encodes JPEGs with libjpeg-turbo, so its image is about 300 MB smaller than the other plugins'.

## Ports

| Port | Direction | Type |
|---|---|---|
| `video` | input | `video` |

## Settings

| Setting | Default | Allowed | What it does |
|---|---|---|---|
| `every_s` | `5` | 1 or more | Seconds between snapshots. Fractions such as `2.5` are fine. |
| `dir` | `"/data"` | a path | The folder, inside the container, to save into. `opencctv deploy` ([#13](https://github.com/ait-vgl/OpenCCTV2/issues/13)) mounts the pipeline's folder `./data/<graph>/` there. |

## What it saves

Files are named `<node>-<YYYYmmdd-HHMMSS>.jpg`, from the time in UTC, such as `snap1-20261209-100525.jpg`. The first is saved as soon as video arrives. After that, snapshots fall on whole multiples of `every_s` on the clock: with 5, at :00, :05, :10 and so on. Two never share a second, so no file is overwritten. Each file appears whole: it is written under a hidden temporary name first, then renamed.

It keeps every file; nothing is deleted. At the default of one every 5 seconds, that is about 17,000 files a day: 1 to 3 GB for 720p video, depending on how detailed the picture is.

It reads every frame of its input, even the ones it doesn't save. `read()` returns frames in order, so a sink that slept between reads would fall behind and save older and older frames (see [`input.hpp`](../../../sdk/cpp/include/opencctv/input.hpp)). Decoding every frame costs about 0.05 of a CPU core for 720p at 25 fps.

If it can't save, for example because the folder isn't writable or the disk is full, it logs the problem once, leaves nothing half-written behind, and keeps trying. A failed save never stops it.

## Build

From the repository root, build the SDK image once, then the plugin:

```bash
docker build -t opencctv/sdk-cpp sdk/cpp
```

```bash
docker build -t opencctv/snapshot:0.1.0 plugins/sink/snapshot
```

## Run it by hand

`opencctv deploy` ([#13](https://github.com/ait-vgl/OpenCCTV2/issues/13)) will start plugins for you. Until then, you can start one yourself with the [environment](../../../docs/plugin-contract.md#the-environment) the CLI would give it. On Linux, start MediaMTX and a [test-pattern](../../source/test-pattern) camera as that plugin's README shows, with its output at `rtsp://localhost:8554/try/cam1/video`. Then, from a folder of your own:

```bash
mkdir -p snapshots
```

```bash
docker run --rm --network host \
  --user "$(id -u):$(id -g)" --volume "$PWD/snapshots:/data" \
  --env OPENCCTV_NODE=snap1 \
  --env OPENCCTV_CONFIG='{"every_s": 5, "dir": "/data"}' \
  --env OPENCCTV_IN_VIDEO=rtsp://localhost:8554/try/cam1/video \
  opencctv/snapshot:0.1.0
```

Snapshots appear in `./snapshots`. `--user` runs the plugin as you, so it can write to your folder and the files are yours. Without it, the plugin runs as the image's unprivileged user and can't write there. `OPENCCTV_CONFIG` must give both settings, as the CLI will. If one is missing, the plugin stops with exit code 2 and names it. Press Ctrl+C to stop the plugin; it exits with code 0.
