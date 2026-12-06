# 0001: What Milestone 0 showed about the video loop

- **Status:** accepted
- **Date:** 6 December 2026

## Context

OpenCCTV 2 stands on one promise: an analytic can read a camera, draw on the video and publish it again, and a person watching in a browser still sees it close to real time. Before designing the SDK around that promise, Milestone 0 tested it with throwaway code.

The test setup ran on one host (AMD Ryzen AI 9 HX PRO 370, 24 threads), CPU only:

- three simulated cameras, 1280×720 at 25 frames a second, H.264;
- the cameras published to a separate MediaMTX standing in for a camera network, and the main media server (MediaMTX 1.22.1) pulled from it, the way it will pull real cameras;
- one C++ motion analytic: FFmpeg to decode, OpenCV background subtraction, x264 to encode;
- a bare WebRTC viewer in Chromium.

Every frame carried a timestamp drawn into the picture. The viewer read it back on every displayed frame, so latency covers the whole path, from the camera encoding the frame to the browser showing it.

The latency and recovery results below come from one clean 30-minute run. During it, the camera the analytic read and the main media server were each restarted once. The CPU figure comes from a separate 5-minute run with three analytics, one per camera.

The Milestone 0 code is not published. This note is the record of what it showed.

## Results

"p95" is the 95th percentile: 95% of frames were faster than this.

| Question | Target | Result |
|---|---|---|
| Raw camera to browser (no analytic), median (p95) | ≤ 500 ms (≤ 700) | **62 ms** (81) |
| Latency added by the analytic, median | ≤ 300 ms | **46 ms** |
| Drift over 30 min (annotated p95, last 5 min minus first 5 min) | ≤ 50 ms | **+3 ms** |
| Annotated video back after a camera restart | ≤ 10 s | **8.1 s**, at normal latency |
| Annotated video back after a media-server restart | ≤ 10 s | **5.1 s**, at normal latency |
| CPU per 1280×720, 25 fps analytic (decode, process, encode) | — | **about 0.44 of a core** |

The analytic's own work (motion detection and drawing) takes about 2 ms a frame, and encoding about 3 ms. Most of the 46 ms it adds comes from the second trip through the media server: reading the stream back, encoding again and publishing again. In the three-analytic run, running three at once didn't change any stream's latency.

## Decisions

1. **The SDK uses FFmpeg's libraries (libav\*).** They met every target, so GStreamer was not tried. What mattered:
   - decoding each frame with several threads (slice threading), never several frames at once (frame threading), which adds delay;
   - low-delay decoding;
   - x264 with zero-latency tuning and no B-frames;
   - a deadline on every blocking call;
   - sending the stream parameters (SPS/PPS) with every keyframe.
2. **A reader that reconnects skips the frames already buffered.** Without this, a reconnecting analytic decoded about a second of old frames in a burst, and the browser then showed its video about 1.2 s late for several seconds, even though it was "playing". With the skip, video came back at normal latency straight away.
3. **A reader retries a lost stream on the same media server at least once a second.** Longer backoff steps can miss the moment the media server brings the stream back. In one test this added several seconds to recovery.
4. **Published video is H.264 constrained baseline**, which every WebRTC browser can play.
5. **Frame timing travels in metadata, not in video timestamps (PTS).** MediaMTX re-times a stream whenever its source reconnects, so PTS can't be used to line results up with video. Capture time and sequence numbers will travel alongside frames when events arrive in Milestone 3.
6. **A player detects stalls by counting decoded frames.** In a WebRTC stream, the video element's `currentTime` keeps advancing even when no frames arrive. Counting decoded frames instead cut recovery after a media-server restart from 11.1 s to 5.1 s. The Milestone 2 web player must do the same.

## Consequences

- The C++ SDK built in Milestone 1 carries decisions 1 to 4, so plugin authors get them for free.
- Recovery after a camera restart has a floor of about 7–8 s when the media server pulls the camera: MediaMTX waits a fixed 5 s or so before pulling a lost source again, then the player waits up to one keyframe interval (2 s here), plus the time to reconnect. Shorter keyframe intervals, or cameras that push to the media server instead of being pulled, would lower it. This matters for real cameras in Milestone 4. Milestone 1's simulated camera publishes straight to the media server, so the floor doesn't apply to it.

## Limits of the evidence

- One host, no network impairment, and one run per configuration. Recovery times vary by up to one keyframe interval from run to run.
- Measured in a Chromium-based browser only. Desktop Chrome and Firefox are still to be checked.
- Only motion detection was tested. Heavier analytics, such as neural-network detectors, add their own processing time on top; that will be measured in Milestone 4.
