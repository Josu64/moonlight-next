# Shared ADB settings for the development commands.
find_adb() {
    if [ -n "${ADB:-}" ]; then
        adb=$ADB
    elif command -v adb >/dev/null 2>&1; then
        adb=adb
    elif [ -x "$HOME/Library/Android/sdk/platform-tools/adb" ]; then
        adb="$HOME/Library/Android/sdk/platform-tools/adb"
    else
        printf '%s\n' 'ADB was not found. Set ADB to the platform-tools executable.' >&2
        return 1
    fi
}

device_adb() {
    if [ -n "${ADB_SERIAL:-}" ]; then
        "$adb" -s "$ADB_SERIAL" "$@"
    else
        "$adb" -d "$@"
    fi
}

require_target() {
    if ! state=$(device_adb get-state) || [ "$state" != device ]; then
        printf '%s\n' 'ADB has no ready target. Connect the handheld or set ADB_SERIAL.' >&2
        return 1
    fi
}

# The legacy daemon only provides PTY shells and discards the remote exit code.
device_shell() {
    marker=MOONLIGHT_REMOTE_STATUS=
    result=$(device_adb shell "(
$1
)
printf '\\n%s%s\\n' '$marker' \"\$?\"") || return 1
    result=$(printf '%s\n' "$result" | tr -d '\r')
    last_line=$(printf '%s\n' "$result" | tail -n 1)
    case "$last_line" in
        "$marker"*) remote_status=${last_line#"$marker"} ;;
        *)
            printf '%s\n' "$result" >&2
            printf '%s\n' 'ADB shell did not report an exit status.' >&2
            return 1
            ;;
    esac
    case "$remote_status" in
        ''|*[!0-9]*) return 1 ;;
    esac
    printf '%s\n' "$result" | sed '$d'
    return "$remote_status"
}
