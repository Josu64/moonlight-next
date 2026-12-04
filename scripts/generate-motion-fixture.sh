#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
output="$root/build/benchmark"
mkdir -p "$output"
stage=$(mktemp -d "$root/build/.motion.XXXXXX")
trap 'rm -f "$stage/moonlight-motion.mp4"; rmdir "$stage"' EXIT

ffmpeg -hide_banner -loglevel error \
    -f lavfi -i 'testsrc2=size=720x480:rate=60' \
    -f lavfi -i 'sine=frequency=440:sample_rate=48000' \
    -t 90 -c:v libx264 -preset fast -crf 20 -bf 0 -g 120 -pix_fmt yuv420p \
    -af 'volume=if(lt(mod(t\,2)\,0.25)\,0.25\,0):eval=frame' \
    -ac 2 -c:a aac -movflags +faststart "$stage/moonlight-motion.mp4"
mv -f "$stage/moonlight-motion.mp4" "$output/moonlight-motion.mp4"

ffprobe -v error -show_entries stream=codec_name,width,height,avg_frame_rate,nb_frames,sample_rate,channels \
    -of compact "$output/moonlight-motion.mp4"
shasum -a 256 "$output/moonlight-motion.mp4"
