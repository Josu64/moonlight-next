#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# shellcheck source=scripts/adb-target.sh
. "$root/scripts/adb-target.sh"

tools=/mnt/SDCARD/Tools/h700
pak="$tools/Moonlight Benchmark.pak"
log=/mnt/SDCARD/.userdata/h700/logs/moonlight-benchmark.txt

case "${1:-}" in
    install|logs) ;;
    *) printf 'Usage: %s install|logs\n' "$0" >&2; exit 2 ;;
esac
find_adb
require_target

if [ "$1" = logs ]; then
    device_shell "cat '$log'"
    exit
fi

runtime="$root/build/baseline"
test -x "$runtime/bin/moonlight"
device_shell "test -d '$tools' && test -d '/mnt/SDCARD/.userdata/h700/Moonlight/keys'" >/dev/null
if device_shell "test -e '$pak'" >/dev/null; then
    echo 'Moonlight Benchmark is already installed. Open it from Tools.'
    exit 1
fi

local_stage=$(mktemp -d "$root/build/.benchmark-pak.XXXXXX")
remote_stage=
cleanup() {
    rm -rf "$local_stage"
    if [ -n "$remote_stage" ]; then
        device_shell "rm -rf '$remote_stage'" >/dev/null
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
mv -nT pak '$pak'
test ! -e pak"
printf 'Installed Tools → Moonlight Benchmark.\n'
