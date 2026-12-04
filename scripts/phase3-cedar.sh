#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
output="$root/build/phase3"
revision=b36a39c18cc36347e417c5df3f04875f4d9652c8
binary="$output/cedar-probe"
checksums="$root/phase3/trimui-v1.1.1.sha256"
mkdir -p "$output"

check_lifecycle_counts() {
    awk -v cycles="$1" '
        /^lifecycle: event=before / {
            if ($6 ~ /^fds=[0-9]+$/ && $7 ~ /^threads=[0-9]+$/) {
                fds = $6
                threads = $7
                baseline = 1
            }
        }
        /^lifecycle: event=closed / {
            ++closed
            if ($6 != fds || $7 != threads)
                leaked = 1
        }
        END { exit (!baseline || leaked || closed != cycles) }
    ' "$2"
}

case "${1:-}" in
    runtime)
        image=$2
        firmware="$output/firmware"
        archive_name=trimui_tg5040_20251128_v1.1.1.zip
        archive_hash=43950ed504b83cca2f553168bf8dfcc17e6d689c02dc621f0f0f26954d182d18
        archive="$firmware/$archive_name"
        mkdir -p "$firmware" "$output/vendor"
        stage=$(mktemp -d "$output/.extract.XXXXXX")
        trap 'rm -rf "$stage"' EXIT
        if [ ! -f "$archive" ]; then
            curl -fLSs --retry 2 --max-time 240 \
                "https://github.com/trimui/firmware_smartpro/releases/download/v1.1.1/$archive_name" \
                -o "$stage/$archive_name"
            printf '%s  %s\n' "$archive_hash" "$stage/$archive_name" | shasum -a 256 -c -
            mv "$stage/$archive_name" "$archive"
        fi
        printf '%s  %s\n' "$archive_hash" "$archive" | shasum -a 256 -c -
        python3 - "$archive" "$stage/trimui-rootfs.ext4" <<'PY'
from pathlib import Path
from zipfile import ZipFile
import hashlib
import sys

rootfs_offset = 18095104
expected_image_hash = "b2c8d1eb3d42aca027babbf9aa038fdcfc60ef4430b529b6e26ccf1280541ebd"
digest = hashlib.sha256()
with ZipFile(sys.argv[1]) as archive, archive.open("trimui_tg5040.awimg") as image:
    prefix = image.read(rootfs_offset + 2048)
    if prefix[rootfs_offset + 1080:rootfs_offset + 1082] != b"\x53\xef":
        raise SystemExit("The pinned root filesystem offset has no ext filesystem magic")
    digest.update(prefix)
    with Path(sys.argv[2]).open("wb") as rootfs:
        rootfs.write(prefix[rootfs_offset:])
        while block := image.read(1024 * 1024):
            digest.update(block)
            rootfs.write(block)
if digest.hexdigest() != expected_image_hash:
    raise SystemExit("The extracted firmware image hash does not match TrimUI v1.1.1")
PY
        awk '{print $2}' "$checksums" > "$stage/libraries.txt"
        docker run --rm --network none --platform linux/arm64 \
            --user "$(id -u):$(id -g)" --mount "type=bind,src=$stage,dst=/extract" \
            "$image" sh -eu -c '
                cd /extract
                while read -r library; do
                    debugfs -R "dump /usr/lib/$library $library" trimui-rootfs.ext4
                    test -s "$library"
                done < libraries.txt
            '
        (cd "$stage" && shasum -a 256 -c "$checksums")
        while read -r _ library; do
            install -m 644 "$stage/$library" "$output/vendor/$library"
        done < "$checksums"
        printf 'Verified the TrimUI decoder runtime in %s/vendor.\n' "$output"
        ;;
    build)
        image=$2
        source_dir=$(mktemp -d "$output/.tsp.XXXXXX")
        trap 'rm -rf "$source_dir"' EXIT
        git -C "$source_dir" init -q
        git -C "$source_dir" fetch -q --depth=1 https://github.com/isalin/moonlight-tsp.git "$revision"
        git -C "$source_dir" checkout -q --detach "$revision"
        git -C "$source_dir" apply "$root/phase3/tsp-headless.patch"
        git -C "$source_dir" apply "$root/phase3/tsp-lifecycle.patch"
        printf '%s\n' '{ SemTimedWait; };' > "$source_dir/cedar-export.list"
        docker run --rm --network none --platform linux/arm64 \
            --user "$(id -u):$(id -g)" --mount "type=bind,src=$source_dir,dst=/probe" \
            --workdir /probe "$image" sh -eu -c '
                make "CC=$CC --sysroot=$SYSROOT" \
                    "CEDAR_LDFLAGS=-Wl,--dynamic-list=/probe/cedar-export.list -ldl -lpthread" \
                    build/tsp-videotest
                readelf -h -l build/tsp-videotest | grep -E "AArch64|ld-linux-aarch64"
                readelf --dyn-syms --wide build/tsp-videotest | grep -w SemTimedWait
            '
        install -m 755 "$source_dir/build/tsp-videotest" "$binary"
        ;;
    test|soak)
        action=$1
        . "$root/scripts/adb-target.sh"
        fixture="$root/build/benchmark/moonlight-motion.mp4"
        vendor=${CEDARC_LIB_DIR:-$output/vendor}
        if [ ! -x "$binary" ] || [ ! -r "$fixture" ]; then
            printf 'Run make cedar-probe and make benchmark-fixture first.\n' >&2
            exit 1
        fi
        (cd "$vendor" && shasum -a 256 -c "$checksums")
        find_adb
        require_target
        run_dir=$(mktemp -d "$output/$action.XXXXXX")
        ffmpeg -nostdin -loglevel error -i "$fixture" -map 0:v:0 -frames:v 120 \
            -c:v copy -bsf:v h264_mp4toannexb,h264_metadata=aud=insert \
            -f h264 "$run_dir/motion.h264"
        pps=$(python3 - "$run_dir/motion.h264" <<'PY'
from pathlib import Path
import re
import sys

stream = Path(sys.argv[1]).read_bytes()
starts = list(re.finditer(rb"\x00\x00\x00?\x01(?=.)", stream, flags=re.DOTALL))
ends = [start.start() for start in starts[1:]] + [len(stream)]
units = [stream[start.end():end] for start, end in zip(starts, ends)]
pps_units = {b"\x00\x00\x00\x01" + unit for unit in units if unit and unit[0] & 31 == 8}
if len(pps_units) != 1:
    raise SystemExit("Expected one PPS in the 120-frame benchmark fixture")
print(pps_units.pop().hex())
PY
        )
        remote=$(device_shell 'mktemp -d /tmp/moonlight-cedar.XXXXXX')
        case "$remote" in
            /tmp/moonlight-cedar.[a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9]) ;;
            *) printf 'Unexpected handheld temporary directory.\n' >&2; exit 1 ;;
        esac
        trap 'device_shell "rm -rf \"$remote\"" >/dev/null || printf "Temporary files remain at %s\n" "$remote" >&2' EXIT
        set -- "$binary" "$run_dir/motion.h264"
        while read -r _ library; do set -- "$@" "$vendor/$library"; done < "$checksums"
        device_adb push "$@" "$remote/"
        setup="set -e
cd '$remote'
chmod 700 cedar-probe
export LD_LIBRARY_PATH='$remote' CEDARC_H264_PLUGIN='$remote/libawh264.so'"
        if [ "$action" = soak ]; then
            soak_status=0
            for mode in reopen continuous; do
                case "$mode" in
                    reopen) loops=20; seconds=60; closes=$loops ;;
                    continuous) loops=45; seconds=110; closes=1 ;;
                esac
                expected=$((loops * 120))
                status=0
                device_shell "$setup
CEDARC_TEST_LIFECYCLE=$mode timeout -k 4 $((seconds + 20)) ./cedar-probe \
    -c h264 -s 720x480 -r 60 -f nv12 -P '$pps' -K -W 8 -S 0 -l $loops -t $seconds \
    motion.h264 > '$mode.log' 2>&1" || status=$?
                device_adb pull "$remote/$mode.log" "$run_dir/$mode.log"
                printf '\nCedar %s test\n' "$mode"
                awk '/^(lifecycle:|summary:|same-frame latency:|cpu:)/ {print}' "$run_dir/$mode.log"
                if [ "$status" -ne 0 ] || ! grep -q \
                    "^summary: .* submitted=$expected pictures=$expected .* errors=0 frame_errors=0 no_frame_buffer=0 " \
                    "$run_dir/$mode.log"; then
                    soak_status=1
                fi
                if ! check_lifecycle_counts "$closes" "$run_dir/$mode.log"; then
                    printf 'Cedar %s test did not return to its initial descriptor and thread counts.\n' "$mode" >&2
                    soak_status=1
                fi
            done
            printf 'Raw lifecycle logs are in %s\n' "$run_dir"
            exit "$soak_status"
        fi
        ffmpeg -nostdin -loglevel error -threads 1 -f h264 -i "$run_dir/motion.h264" \
            -pix_fmt nv12 -f rawvideo "$run_dir/reference.nv12"
        status=0
        device_shell "$setup
            CEDARC_DUMP_NV12=decoded.nv12 timeout -k 4 25 ./cedar-probe \
            -c h264 -s 720x480 -r 60 -f nv12 -P '$pps' -K -W 8 -S 0 motion.h264 > decoder.log 2>&1" || status=$?
        device_adb pull "$remote/decoder.log" "$run_dir/decoder.log"
        awk '/^(summary:|drain:|cpu:|same-frame latency:|decode call:|semwait:)/ {print}' "$run_dir/decoder.log"
        printf 'Raw verification data is in %s\n' "$run_dir"
        [ "$status" -eq 0 ]
        device_adb pull "$remote/decoded.nv12" "$run_dir/decoded.nv12"
        test "$(wc -c < "$run_dir/reference.nv12" | tr -d ' ')" -eq 62208000
        grep -q '^drain: before=120 after=120 submitted=120' "$run_dir/decoder.log"
        grep -q '^summary: .* errors=0 frame_errors=0 no_frame_buffer=0 ' "$run_dir/decoder.log"
        cmp "$run_dir/reference.nv12" "$run_dir/decoded.nv12"
        printf 'All 120 Cedar-decoded NV12 frames match FFmpeg byte for byte.\n'
        ;;
    *) printf 'Usage: %s runtime IMAGE | build IMAGE | test | soak\n' "$0" >&2; exit 2 ;;
esac
