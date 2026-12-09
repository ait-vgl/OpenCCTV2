#!/usr/bin/env bash
# Waits up to 30 s for an RTSP stream to appear, then checks its picture size.
#
#   .github/scripts/expect-stream.sh rtsp://localhost:8554/ci/cam1/video 640,360
set -euo pipefail
url=$1
expected=$2
size=""
for _ in $(seq 30); do
  size=$(docker run --rm --network host --entrypoint /ffprobe mwader/static-ffmpeg:7.1 \
    -v error -rtsp_transport tcp -select_streams v \
    -show_entries stream=width,height -of csv=p=0 "$url") && break
  sleep 1
done
echo "$url: ${size:-no stream}"
test "$size" = "$expected"
