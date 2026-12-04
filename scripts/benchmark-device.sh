#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# shellcheck source=scripts/adb-target.sh
. "$root/scripts/adb-target.sh"

tools=/mnt/SDCARD/Tools/h700
pak="$tools/Moonlight Benchmark.pak"
system=/mnt/SDCARD/.system/h700
userdata=/mnt/SDCARD/.userdata/h700
logs="$userdata/logs"
action=${1:-}
mode=${2:-}
host=${3:-}

case "$action" in
    install|update|check) [ "$#" -eq 1 ] || exit 2 ;;
    pass)
        [ "$#" -le 3 ] || exit 2
        case "$mode" in planar|nv12) ;; *) exit 2 ;; esac
        case "$host" in -*|.*|*[!a-zA-Z0-9.-]*) exit 2 ;; esac
        [ "${#host}" -le 253 ] || exit 2
        ;;
    logs)
        [ "$#" -le 2 ] || exit 2
        case "$mode" in ''|planar|nv12) ;; *) exit 2 ;; esac
        ;;
    *) printf 'Usage: %s install | update | check | pass planar|nv12 [HOST] | logs [planar|nv12]\n' "$0" >&2; exit 2 ;;
esac
find_adb
require_target

case "$action" in
    logs)
        device_shell "cat '$logs/moonlight-benchmark${mode:+-$mode}.txt'"
        exit
        ;;
    check|pass)
        args=--check-nv12
        if [ "$action" = pass ]; then
            args="--nv12 $mode ${host:+$host}"
        fi
        device_shell "
            if [ '$action' = pass ] && pidof moonlight moonlight-frontend >/dev/null; then
                echo 'Exit Moonlight Preview or the active stream before this benchmark.' >&2
                exit 1
            fi
            PLATFORM=h700 SYSTEM_PATH='$system' USERDATA_PATH='$userdata' LOGS_PATH='$logs' \
                '$pak/launch.sh' $args"
        exit
        ;;
esac

runtime="$root/build/baseline"
vendor="$root/build/phase3/vendor"
test -x "$runtime/bin/moonlight"
device_shell "test -d '$tools' && test -d '/mnt/SDCARD/.userdata/h700/Moonlight/keys'" >/dev/null
if [ "$action" = install ] && device_shell "test -e '$pak'" >/dev/null; then
    echo 'Moonlight Benchmark is already installed. Open it from Tools.'
    exit 1
fi

local_stage=$(mktemp -d "$root/build/.benchmark-pak.XXXXXX")
remote_stage=
cleanup() {
    rm -rf "$local_stage"
    if [ -n "$remote_stage" ]; then
        device_shell "if [ -d '$remote_stage/previous' ] && [ ! -e '$pak' ]; then
    echo 'Kept previous Benchmark at $remote_stage/previous' >&2
else
    rm -rf '$remote_stage'
fi"
    fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

source_pak="$local_stage/pak"
mkdir "$source_pak"
cp "$root/baseline/benchmark-launch.sh" "$source_pak/launch.sh"
chmod +x "$source_pak/launch.sh"
cp "$root/baseline/benchmark-pak.json" "$source_pak/pak.json"
for directory in bin lib share licenses; do
    ln -s "$runtime/$directory" "$source_pak/$directory"
done
if [ -d "$vendor" ]; then
    manifest="$root/phase3/trimui-v1.1.1.sha256"
    (cd "$vendor" && shasum -a 256 -c "$manifest")
    mkdir "$source_pak/cedar"
    while read -r _ library; do
        ln -s "$vendor/$library" "$source_pak/cedar/$library"
    done < "$manifest"
fi
archive="$local_stage/pak.tar.gz"
COPYFILE_DISABLE=1 tar -chzf "$archive" -C "$local_stage" pak

stage_reply=$(device_shell "mktemp -d '$tools/.moonlight-benchmark.XXXXXX'")
candidate=$(printf '%s\n' "$stage_reply" | sed '/^$/d')
case "$candidate" in
    "$tools"/.moonlight-benchmark.[a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9])
        remote_stage=$candidate
        ;;
    *) printf 'Unexpected temporary path from handheld.\n' >&2; exit 1 ;;
esac
checksum=$(shasum -a 256 "$archive")
device_adb push "$archive" "$remote_stage/pak.tar.gz"
device_shell "set -e
cd '$remote_stage'
printf '%s  %s\n' '${checksum%% *}' pak.tar.gz | sha256sum -c -
tar -xzf pak.tar.gz
test -x pak/bin/moonlight
test -x pak/launch.sh
if [ '$action' = update ]; then
    test -x '$pak/launch.sh'
    test -x '$pak/bin/moonlight'
    if pidof moonlight >/dev/null; then
        echo 'Exit the active stream before updating the Benchmark Pak.' >&2
        exit 1
    fi
    mv -T '$pak' previous
    if ! mv -nT pak '$pak' || [ -e pak ]; then
        if [ ! -e '$pak' ]; then mv -nT previous '$pak'; fi
        exit 1
    fi
else
    mv -nT pak '$pak'
fi
test ! -e pak"
printf 'Tools → Moonlight Benchmark is ready.\n'
