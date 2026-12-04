#!/bin/sh
set -eu

: "${LOGS_PATH:?NextUI did not provide LOGS_PATH}"
: "${SYSTEM_PATH:?NextUI did not provide SYSTEM_PATH}"
: "${USERDATA_PATH:?NextUI did not provide USERDATA_PATH}"
pak_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$pak_dir"

if [ "${PLATFORM:-}" != h700 ]; then
    echo 'The Moonlight benchmark requires NextUI h700.'
    exit 1
fi

upload=
check_nv12=false
case "$#:${1:-}" in
    0:) ;;
    1:--check-nv12) check_nv12=true ;;
    2:--nv12|3:--nv12)
        upload=$2
        case "$upload" in planar|nv12) ;; *) exit 2 ;; esac
        shift 2
        ;;
    *) exit 2 ;;
esac

if [ "$check_nv12" = false ]; then
    log_suffix=${upload:+-$upload}
    exec >"$LOGS_PATH/moonlight-benchmark$log_suffix.txt" 2>&1
    printf 'Benchmark started=%s device=%s\n' "$(date '+%Y-%m-%d %H:%M:%S %z')" "${DEVICE:-}"
fi

export SDL_VIDEODRIVER=mali SDL_AUDIODRIVER=alsa
export LD_LIBRARY_PATH="$SYSTEM_PATH/lib:$pak_dir/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XDG_DATA_DIRS="$pak_dir/share"
keys="$USERDATA_PATH/Moonlight/keys"
if [ ! -d "$keys" ]; then
    echo 'Pair the device with the host before starting this benchmark.'
    exit 1
fi

if [ -n "$upload" ] || [ "$check_nv12" = true ]; then
    if [ ! -r cedar/libawh264.so ]; then
        echo 'The NV12 comparison requires the verified Cedar runtime in this Pak.' >&2
        exit 1
    fi
    export CEDARC_H264_PLUGIN="$pak_dir/cedar/libawh264.so"
    export LD_LIBRARY_PATH="$LD_LIBRARY_PATH:$pak_dir/cedar"
    if [ "$check_nv12" = true ]; then
        LC_ALL=C /bin/time -p ./bin/moonlight help >/dev/null
        echo 'Moonlight Benchmark can load its client and timing tool. Cedar runtime is staged.'
        exit
    fi
    export MOONLIGHT_CEDAR_UPLOAD="$upload" SDL_RENDER_VSYNC=0
    export MOONLIGHT_INPUT_BEFORE_RENDER=0 MOONLIGHT_TEST_TRACE=0
fi

run_stream() {
    mode=$1
    seconds=$2
    shift 2
    set -- ./bin/moonlight stream -verbose -platform sdl -codec h264 \
        -width 720 -height 480 -fps 60 -bitrate 8000 -nosops \
        -mapping "$XDG_DATA_DIRS/moonlight/gamecontrollerdb.txt" -keydir "$keys" -app Desktop "$@"
    if [ -n "$upload" ]; then
        set -- /bin/time -p "$@"
    fi
    printf '\nStarting %s benchmark session\n' "$mode"
    LC_ALL=C MOONLIGHT_TEST_QUEUED=$mode MOONLIGHT_TEST_SECONDS=$seconds \
        timeout -k 5 "$((seconds + 23))" "$@"
}

if [ -n "$upload" ]; then
    printf 'NV12 benchmark upload=%s duration=60\n' "$upload"
    printf 'Benchmark engine SHA-256: '
    sha256sum ./bin/moonlight
    run_stream 1 60 -quitappafter "$@"
else
    run_stream 0 42
    run_stream 1 42 -quitappafter
fi
echo 'Benchmark finished.'
