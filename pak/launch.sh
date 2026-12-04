#!/bin/sh
set -eu

pak_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
: "${LOGS_PATH:?NextUI did not provide LOGS_PATH}"
log="$LOGS_PATH/moonlight-phase1.txt"
exec >"$log" 2>&1

printf 'started=%s\n' "$(date '+%Y-%m-%d %H:%M:%S %z')"
printf 'platform=%s\ndevice=%s\nsdcard=%s\nsystem=%s\nuserdata=%s\nlogs=%s\n' \
    "${PLATFORM:-}" "${DEVICE:-}" "${SDCARD_PATH:-}" "${SYSTEM_PATH:-}" "${USERDATA_PATH:-}" "$LOGS_PATH"

if [ "${PLATFORM:-}" != h700 ]; then
    printf '%s\n' 'Moonlight Phase 1 requires NextUI h700.'
    exit 1
fi

: "${USERDATA_PATH:?NextUI did not provide USERDATA_PATH}"
userdata="$USERDATA_PATH/Moonlight"
mkdir -p "$userdata"
test_file=$(mktemp "$userdata/.phase1.XXXXXX")
rm -f "$test_file"
printf 'userdata writable=%s\n' "$userdata"

status=0
"$pak_dir/moonlight-smoke" || status=$?
printf 'exit=%s\n' "$status"
exit "$status"
