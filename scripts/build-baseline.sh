#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
source_dir="$root/build/sources/ffmpeg-6.1.6"
archive="$source_dir/ffmpeg.tar.xz"
checksum=d4fcb164028dd3beee5d92c0ac72e46aac6973c75ea12dc14de07bf8f407370a
mkdir -p "$source_dir"
stage=$(mktemp -d "$root/build/.baseline.XXXXXX")
trap 'rm -rf "$stage"' EXIT

if [ ! -f "$archive" ]; then
    curl -fLSs --max-time 120 https://ffmpeg.org/releases/ffmpeg-6.1.6.tar.xz -o "$stage/ffmpeg.tar.xz"
    printf '%s  %s\n' "$checksum" "$stage/ffmpeg.tar.xz" | shasum -a 256 -c
    mv -f "$stage/ffmpeg.tar.xz" "$archive"
else
    printf '%s  %s\n' "$checksum" "$archive" | shasum -a 256 -c
fi

docker buildx build --platform linux/arm64 --build-context "ffmpeg-source=$source_dir" \
    --build-context "cedar-probe-source=$root/phase3" \
    --output "type=local,dest=$stage/runtime" "$root/baseline"
rm -rf "$root/build/baseline"
mv "$stage/runtime" "$root/build/baseline"
printf '%s\n' 'Built the development runtime in build/baseline.'
