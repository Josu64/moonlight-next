#!/bin/sh
set -eu

: "${LOGS_PATH:?NextUI did not provide LOGS_PATH}"
: "${SYSTEM_PATH:?NextUI did not provide SYSTEM_PATH}"
: "${USERDATA_PATH:?NextUI did not provide USERDATA_PATH}"
pak_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$pak_dir"
exec >"$LOGS_PATH/moonlight-benchmark.txt" 2>&1

if [ "${PLATFORM:-}" != h700 ]; then
    echo 'The Moonlight benchmark requires NextUI h700.'
    exit 1
fi

export SDL_VIDEODRIVER=mali SDL_AUDIODRIVER=alsa
export LD_LIBRARY_PATH="$SYSTEM_PATH/lib:$pak_dir/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XDG_DATA_DIRS="$pak_dir/share"
printf 'Benchmark started=%s device=%s\n' "$(date '+%Y-%m-%d %H:%M:%S %z')" "${DEVICE:-}"
keys="$USERDATA_PATH/Moonlight/keys"
if [ ! -d "$keys" ]; then
    echo 'Pair the device with the host before starting this benchmark.'
    exit 1
fi

run_stream() {
    mode=$1
    shift
    printf '\nStarting %s benchmark session\n' "$mode"
    MOONLIGHT_TEST_QUEUED=$mode MOONLIGHT_TEST_SECONDS=42 \
        timeout -k 5 65 ./bin/moonlight stream -verbose -platform sdl -codec h264 \
        -width 720 -height 480 -fps 60 -bitrate 8000 -nosops \
        -mapping "$XDG_DATA_DIRS/moonlight/gamecontrollerdb.txt" -keydir "$keys" -app Desktop "$@"
}

run_stream 0
run_stream 1 -quitappafter
echo 'Benchmark finished.'
