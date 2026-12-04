#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# shellcheck source=scripts/adb-target.sh
. "$root/scripts/adb-target.sh"

keys=/mnt/SDCARD/.userdata/h700/Moonlight/keys
runtime="$root/build/baseline"
action=${1:-}
host=${2:-}
seconds=${MOONLIGHT_TEST_SECONDS:-30}
upload=${MOONLIGHT_CEDAR_UPLOAD:-planar}
vsync=${SDL_RENDER_VSYNC:-}
trace=${MOONLIGHT_TEST_TRACE:-0}
input_before_render=${MOONLIGHT_INPUT_BEFORE_RENDER:-0}
dedicated_reader=${MOONLIGHT_DEDICATED_READER:-0}

case "$action" in
    check) [ "$#" -eq 1 ] || exit 2 ;;
    list) [ "$#" -le 2 ] || exit 2 ;;
    pair|stream) [ "$#" -eq 3 ] || exit 2 ;;
    *)
        printf 'Usage: %s check | list [HOST] | pair HOST PIN | stream HOST APP\n' "$0" >&2
        exit 2
        ;;
esac

case "$host" in
    -*|*[![:alnum:].-]*) printf 'Use an IPv4 address or DNS hostname.\n' >&2; exit 2 ;;
esac
if [ "${#host}" -gt 100 ] || { [ -z "$host" ] && [ "$action" != check ] && [ "$action" != list ]; }; then
    printf 'Invalid host address.\n' >&2
    exit 2
fi
if [ "$action" = pair ]; then
    case "$3" in
        [1-9][0-9][0-9][0-9]) ;;
        *) printf 'Enter a four-digit PIN from 1000 through 9999.\n' >&2; exit 2 ;;
    esac
fi
if [ "$action" = stream ]; then
    case "$trace" in
        0|1) ;;
        *) printf 'Set MOONLIGHT_TEST_TRACE to 0 or 1.\n' >&2; exit 2 ;;
    esac
    case "$input_before_render" in
        0|1) ;;
        *) printf 'Set MOONLIGHT_INPUT_BEFORE_RENDER to 0 or 1.\n' >&2; exit 2 ;;
    esac
    case "$dedicated_reader" in
        0|1) ;;
        *) printf 'Set MOONLIGHT_DEDICATED_READER to 0 or 1.\n' >&2; exit 2 ;;
    esac
    case "$vsync" in
        ''|0|1) ;;
        *) printf 'Set SDL_RENDER_VSYNC to 0 or 1.\n' >&2; exit 2 ;;
    esac
    case "$upload" in
        planar|nv12) ;;
        *) printf 'Set MOONLIGHT_CEDAR_UPLOAD to planar or nv12.\n' >&2; exit 2 ;;
    esac
    case "$seconds" in
        0*|*[!0-9]*) printf 'Use a stream duration of 1–3600 seconds.\n' >&2; exit 2 ;;
    esac
    if [ "${#seconds}" -gt 4 ] || [ "$seconds" -gt 3600 ]; then
        printf 'Use a stream duration of 1–3600 seconds.\n' >&2
        exit 2
    fi
fi

if [ ! -x "$runtime/bin/moonlight" ]; then
    printf 'Build the ARM64 baseline with make baseline.\n' >&2
    exit 1
fi

find_adb
require_target
if ! device_shell 'test -d /mnt/SDCARD/.system/h700 && test -d /mnt/SDCARD/.userdata/h700/Moonlight' >/dev/null; then
    printf 'Expected a NextUI h700 target with the Moonlight development Pak initialized.\n' >&2
    exit 1
fi

archive=$(mktemp "$root/build/.baseline-runtime.XXXXXX")
stage=
cleanup() {
    rm -f "$archive"
    if [ -n "$stage" ]; then
        device_shell "rm -rf '$stage'" >/dev/null
    fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP
COPYFILE_DISABLE=1 tar -chf "$archive" -C "$runtime" bin lib share

stage_reply=$(device_shell 'mktemp -d /tmp/moonlight-baseline.XXXXXX')
stage=$(printf '%s\n' "$stage_reply" | sed '/^$/d')
suffix=${stage#/tmp/moonlight-baseline.}
case "$suffix" in
    *[!a-zA-Z0-9]*) stage=; exit 1 ;;
esac
if [ "$stage" = "$suffix" ] || [ "${#suffix}" -ne 6 ]; then
    stage=
    printf 'Unexpected temporary path from handheld.\n' >&2
    exit 1
fi

device_adb push "$archive" "$stage/runtime.tar"
device_shell "tar -xf '$stage/runtime.tar' -C '$stage' && rm '$stage/runtime.tar'" >/dev/null

cedar_environment='unset CEDARC_H264_PLUGIN'
queue_environment=
vsync_environment=
if [ "$action" = stream ] && [ "${MOONLIGHT_TEST_QUEUED:-0}" = 1 ]; then
    queue_environment='export MOONLIGHT_TEST_QUEUED=1'
fi
if [ "$action" = stream ] && [ -n "$vsync" ]; then
    vsync_environment="export SDL_RENDER_VSYNC=$vsync"
fi
stage_cedar_runtime() {
    set --
    while read -r _ library; do set -- "$@" "$vendor/$library"; done < "$checksums"
    device_shell "mkdir '$stage/cedar'" || return
    device_adb push "$@" "$stage/cedar/"
}
if [ "$action" = stream ] && [ "${MOONLIGHT_DECODER:-auto}" != ffmpeg ]; then
    vendor=${CEDARC_LIB_DIR:-$root/build/phase3/vendor}
    checksums="$root/phase3/trimui-v1.1.1.sha256"
    if [ -d "$vendor" ]; then
        if (cd "$vendor" && shasum -a 256 -c "$checksums") && stage_cedar_runtime; then
            cedar_environment="export CEDARC_H264_PLUGIN='$stage/cedar/libawh264.so'
export LD_LIBRARY_PATH=\"\$LD_LIBRARY_PATH:$stage/cedar\"
export MOONLIGHT_TEST_QUEUED=1"
        else
            printf 'Verified Cedar runtime could not be staged. Using FFmpeg.\n' >&2
        fi
    fi
fi

shell_quote() {
    printf "'"
    printf '%s' "$1" | sed "s/'/'\\\\''/g"
    printf "'"
}

setup="set -e
cd '$stage'
export LD_LIBRARY_PATH='/mnt/SDCARD/.system/h700/lib:$stage/lib'
$queue_environment
$vsync_environment
$cedar_environment
export SDL_VIDEODRIVER=mali SDL_AUDIODRIVER=alsa
export XDG_DATA_DIRS='$stage/share'
umask 077
mkdir -p '$keys'"

case "$action" in
    check)
        device_shell "$setup
./bin/moonlight help | sed -n '1p'
./bin/sdl-check"
        ;;
    list)
        if [ -n "$host" ]; then
            device_shell "$setup
timeout 15 ./bin/moonlight list -keydir '$keys' '$host'"
        else
            device_shell "$setup
timeout 15 ./bin/moonlight list -keydir '$keys'"
        fi
        ;;
    pair)
        printf 'Enter PIN %s in the Windows host dashboard.\n' "$3"
        device_shell "$setup
timeout 90 ./bin/moonlight pair -pin '$3' -keydir '$keys' '$host'"
        ;;
    stream)
        app=$(shell_quote "$3")
        device_shell "$setup
MOONLIGHT_TEST_SECONDS=$seconds MOONLIGHT_CEDAR_UPLOAD=$upload MOONLIGHT_TEST_TRACE=$trace \
MOONLIGHT_INPUT_BEFORE_RENDER=$input_before_render MOONLIGHT_DEDICATED_READER=$dedicated_reader \
    timeout -k 5 $((seconds + 25)) ./bin/moonlight stream -verbose -platform sdl -codec h264 \
    -width 720 -height 480 -fps 60 -bitrate 8000 -nosops -quitappafter \
    -mapping '$stage/share/moonlight/gamecontrollerdb.txt' -keydir '$keys' -app $app '$host'"
        ;;
esac
