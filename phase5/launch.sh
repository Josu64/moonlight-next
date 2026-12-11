#!/bin/sh
set -eu

: "${SYSTEM_PATH:?NextUI did not provide SYSTEM_PATH}"
: "${USERDATA_PATH:?NextUI did not provide USERDATA_PATH}"
pak_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$pak_dir"

if [ "${PLATFORM:-}" != h700 ]; then
    echo 'Moonlight Next requires NextUI h700.' >&2
    exit 1
fi
case "${pak_dir##*/}" in
    'Moonlight Test.pak')
        export MOONLIGHT_PRODUCT_NAME='Moonlight Test'
        userdata="$USERDATA_PATH/MoonlightTest"
        log_name=moonlight-test.txt
        ;;
    *)
        export MOONLIGHT_PRODUCT_NAME='Moonlight Next'
        userdata="$USERDATA_PATH/Moonlight"
        log_name=moonlight-next.txt
        ;;
esac
if [ "$#" -eq 0 ]; then
    : "${LOGS_PATH:?NextUI did not provide LOGS_PATH}"
    exec >"$LOGS_PATH/$log_name" 2>&1
fi

umask 077
export MOONLIGHT_HOSTS="$userdata/hosts.tsv" MOONLIGHT_KEYDIR="$userdata/keys"
export MOONLIGHT_MOUSE_SPEED_FILE="$userdata/mouse-speed"
export MOONLIGHT_MOUSE_CONTROLS_FILE="$userdata/mouse-controls"
unset MOONLIGHT_EXPERIMENTAL_CONTROLLER_READER
if [ -f "$userdata/enable-experimental-controller-reader" ]; then
    export MOONLIGHT_EXPERIMENTAL_CONTROLLER_READER=1
fi
mkdir -p "$MOONLIGHT_KEYDIR"
MOONLIGHT_LEGACY_HOST=
MOONLIGHT_LEGACY_LABEL=
if [ -f host ]; then IFS= read -r MOONLIGHT_LEGACY_HOST < host || :; fi
if [ -f host-label ]; then IFS= read -r MOONLIGHT_LEGACY_LABEL < host-label || :; fi
export MOONLIGHT_LEGACY_HOST MOONLIGHT_LEGACY_LABEL
export SDL_VIDEODRIVER=mali SDL_AUDIODRIVER=alsa
export MOONLIGHT_NEXTUI_LIBRARY_PATH="${LD_LIBRARY_PATH:-}"
export LD_LIBRARY_PATH="$SYSTEM_PATH/lib:$pak_dir/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
export XDG_DATA_DIRS="$pak_dir/share"

lid_path=/sys/class/power_supply/axp2202-battery/hallkey
unset MOONLIGHT_LID_STATE_PATH MOONLIGHT_POWER_SUSPEND
if [ "${DEVICE:-}" = rg34xxsp ] && [ -x "$SYSTEM_PATH/bin/suspend" ]; then
    export MOONLIGHT_POWER_SUSPEND=1
    if [ -r "$lid_path" ]; then
        export MOONLIGHT_LID_STATE_PATH="$lid_path"
    fi
fi

exec ./bin/moonlight-frontend "$@"
