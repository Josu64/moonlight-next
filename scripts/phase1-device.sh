#!/bin/sh
set -eu

script_dir=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(dirname "$script_dir")
# shellcheck source=scripts/adb-target.sh
. "$script_dir/adb-target.sh"

tools_path=/mnt/SDCARD/Tools/h700
pak="$tools_path/Moonlight.pak"
log=/mnt/SDCARD/.userdata/h700/logs/moonlight-phase1.txt
binary="$root/build/h700/moonlight-smoke"

cleanup_stage() {
    device_shell "if [ -d '$stage' ]; then
        rm -f '$stage/moonlight-smoke' '$stage/launch.sh' '$stage/pak.json' '$stage/.moonlight-phase1'
        rmdir '$stage'
    fi" >/dev/null
}

create_stage() {
    prefix=$1
    stage=$(device_shell "mktemp -d '$prefix.XXXXXX'")
    stage=$(printf '%s\n' "$stage" | sed '/^$/d')
    suffix=${stage#"$prefix."}
    case "$suffix" in
        *[!a-zA-Z0-9]*)
            printf '%s\n' 'Unexpected temporary path from handheld.' >&2
            exit 1
            ;;
    esac
    if [ "$stage" = "$suffix" ] || [ "${#suffix}" -ne 6 ]; then
        printf '%s\n' 'Unexpected temporary path from handheld.' >&2
        exit 1
    fi
    trap cleanup_stage EXIT
    trap 'exit 130' INT
    trap 'exit 143' TERM HUP
}

verify_binary() {
    expected=$(shasum -a 256 "$binary")
    device_shell "printf '%s  %s\\n' '${expected%% *}' '$stage/moonlight-smoke' | sha256sum -c -"
}

action=${1:-}
case "$action" in
    doctor|smoke|deploy|logs) ;;
    *) printf 'Usage: %s doctor|smoke|deploy|logs\n' "$0" >&2; exit 2 ;;
esac

if [ "$action" = doctor ]; then
    printf 'Host: %s\n' "$(uname -sm)"
    docker version --format 'Docker server: {{.Server.Version}} ({{.Server.Arch}})'
fi
find_adb
require_target
if ! device_shell "test -d /mnt/SDCARD/.system/h700 && test -d '$tools_path'" >/dev/null; then
    printf '%s\n' 'The connected ADB target did not expose the expected NextUI H700 layout.' >&2
    exit 1
fi

case "$action" in
    doctor)
        "$adb" version
        device_shell 'uname -smr; /lib/ld-linux-aarch64.so.1 --version | sed -n "1p"'
        ;;
    smoke)
        create_stage /tmp/moonlight-phase1
        device_adb push "$binary" "$stage/moonlight-smoke"
        verify_binary
        device_shell "cd '$stage' && chmod +x moonlight-smoke || exit 1
./moonlight-smoke
status=\$?
printf 'exit=%s\\n' \"\$status\"
exit \"\$status\""
        ;;
    deploy)
        create_stage "$tools_path/.moonlight-phase1"
        device_adb push "$binary" "$root/pak/launch.sh" "$root/pak/pak.json" "$stage/"
        verify_binary
        device_shell "set -e
test -x '$stage/launch.sh'
test -x '$stage/moonlight-smoke'
touch '$stage/.moonlight-phase1'
if [ -e '$pak' ]; then
    if [ ! -f '$pak/.moonlight-phase1' ] ||
        ! cmp -s '$stage/launch.sh' '$pak/launch.sh' ||
        ! cmp -s '$stage/pak.json' '$pak/pak.json'; then
        echo 'Existing Moonlight.pak has different launcher or metadata. Deployment left it alone.' >&2
        exit 1
    fi
    mv -fT '$stage/moonlight-smoke' '$pak/moonlight-smoke'
else
    mv -nT '$stage' '$pak'
    if [ -d '$stage' ]; then
        echo 'Moonlight.pak appeared during deployment. Retry.' >&2
        exit 1
    fi
fi"
        printf 'Deployed %s\n' "$pak"
        ;;
    logs)
        device_shell "if [ ! -f '$log' ]; then
    echo 'Moonlight has no launch log. Open Tools > Moonlight on the handheld.' >&2
    exit 1
fi
cat '$log'"
        ;;
esac
