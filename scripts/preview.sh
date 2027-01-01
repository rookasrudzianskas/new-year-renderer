#!/bin/bash
# Real-time review copy. The final master uses a separate 10-bit workflow.
set -euo pipefail
cd "$(dirname "$0")/.."
make -j2
mkdir -p renders
build/midnight --width 1280 --spp "${SPP:-6}" --frames 480 |
  ffmpeg -y -v error -f rawvideo -pixel_format rgba64le -video_size 1280x720 -framerate 24 -i pipe:0 \
    -i audio/midnight.flac -vf 'scale=out_color_matrix=bt709:out_range=tv,format=yuv420p' \
    -c:v libx264 -preset fast -crf 14 -colorspace bt709 -color_trc bt709 -color_primaries bt709 \
    -c:a aac -b:a 320k -movflags +faststart -t 20 renders/preview.mp4
