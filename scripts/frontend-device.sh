#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
# shellcheck source=scripts/adb-target.sh
. "$root/scripts/adb-target.sh"

tools=/mnt/SDCARD/Tools/h700
preview_pak="$tools/Moonlight Preview.pak"
system=/mnt/SDCARD/.system/h700
userdata=/mnt/SDCARD/.userdata/h700
action=${1:-}

case "$action" in
    test-*) product_name='Moonlight Test'; log_name=moonlight-test.txt ;;
    *) product_name='Moonlight Next'; log_name=moonlight-next.txt ;;
esac
pak_name="$product_name.pak"
pak="$tools/$pak_name"

case "$action" in
    install)
        host=${2:-}
        label=${3:-$host}
        case "$host" in
            -*|.*|*[!a-zA-Z0-9.-]*)
                echo 'Supply the initial host as an IPv4 address or DNS name.' >&2; exit 2 ;;
        esac
        [ "${#host}" -le 253 ] && [ "${#label}" -le 127 ] || exit 2
        ;;
    update|check|discover|logs|package|test-deploy|test-check|test-logs) ;;
    *) echo 'Usage: frontend-device.sh install [HOST [NAME]] | update | check | discover | logs | package | test-deploy | test-check | test-logs' >&2; exit 2 ;;
esac

if [ "$action" != package ]; then
    find_adb
    require_target
    device_shell "test -x '$system/bin/nextval.elf' && test -d '$tools'" >/dev/null
    case "$action" in
        check|discover|test-check)
            device_shell "DEVICE=\"\${DEVICE:-\$(uname -n)}\" PLATFORM=h700 SDCARD_PATH=/mnt/SDCARD SYSTEM_PATH='$system' \
USERDATA_PATH='$userdata' '$pak/launch.sh' --${action#test-}"
            exit
            ;;
        logs|test-logs)
            device_shell "cat '$userdata/logs/$log_name'"
            exit
            ;;
    esac
fi

runtime="$root/build/baseline"
frontend="$root/build/phase5"
vendor="$root/build/phase3/vendor"
test -x "$runtime/bin/moonlight"
test -x "$frontend/moonlight-frontend"
if [ "$action" = install ] && device_shell "test -e '$pak' || test -e '$preview_pak'" >/dev/null; then
    echo 'Moonlight Next or Moonlight Preview is already installed. Run frontend-update.' >&2
    exit 1
fi

local_stage=$(mktemp -d "$root/build/.moonlight-next.XXXXXX")
remote_stage=
cleanup() {
    rm -rf "$local_stage"
    if [ -n "$remote_stage" ]; then
        device_shell "if [ -d '$remote_stage/previous' ] && [ -d '$remote_stage/pak' ]; then
    echo 'Kept interrupted update at $remote_stage' >&2
else
    rm -rf '$remote_stage'
fi"
    fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

source_pak="$local_stage/pak"
mkdir -p "$source_pak/bin"
install -m 755 "$root/phase5/launch.sh" "$root/phase5/engine.sh" "$source_pak/"
cp "$root/pak.json" "$root/LICENSE" "$root/baseline/NOTICE.md" "$source_pak/"
if [ "$action" = test-deploy ]; then
    python3 -c '
import json
import pathlib
import sys

path = pathlib.Path(sys.argv[1])
metadata = json.loads(path.read_text())
metadata["name"] = sys.argv[2]
path.write_text(json.dumps(metadata, indent=2) + "\n")
' "$source_pak/pak.json" "$product_name"
fi
if [ "$action" = install ] && [ -n "$host" ]; then
    printf '%s\n' "$host" > "$source_pak/host"
    printf '%s\n' "$label" > "$source_pak/host-label"
fi
ln -s "$runtime/bin/moonlight" "$frontend/moonlight-frontend" "$source_pak/bin/"
ln -s "$runtime/lib" "$runtime/share" "$source_pak/"
cp -R "$runtime/licenses" "$source_pak/licenses"
cp "$frontend/apostrophe-license.txt" "$source_pak/licenses/"
if [ "$action" != package ] && [ -d "$vendor" ]; then
    manifest="$root/phase3/trimui-v1.1.1.sha256"
    (cd "$vendor" && shasum -a 256 -c "$manifest")
    mkdir "$source_pak/cedar"
    while read -r _ library; do
        ln -s "$vendor/$library" "$source_pak/cedar/"
    done < "$manifest"
fi

if [ "$action" = package ]; then
    filename=$(python3 -c '
import json
from pathlib import Path
import re
import sys

metadata = Path(sys.argv[1])
pak = json.loads(metadata.read_text(encoding="utf-8"))
version = pak["version"]
if not re.fullmatch(r"v[0-9]+\.[0-9]+\.[0-9]+", version):
    sys.exit("Invalid Pak version")
filename = pak["release_filename"]
if not re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9._-]*\.zip", filename):
    sys.exit("Invalid Pak release filename")
repo_url = pak["repo_url"].rstrip("/")
release_url = f"{repo_url}/releases/tag/{version}"
source_archive = f"Moonlight-Next-{version[1:]}-source.tar.gz"
metadata.with_name("SOURCE.txt").write_text(
    f"Moonlight Next {version} corresponding source\n\n"
    f"Download {source_archive} from {release_url}\n",
    encoding="utf-8",
)
print(filename)
' "$source_pak/pak.json")
    cp "$runtime/build-packages.txt" "$source_pak/licenses/build-packages.txt"
    python3 - "$source_pak" "$local_stage/$filename" <<'PY'
import os
from pathlib import Path
import sys
from zipfile import ZIP_DEFLATED, ZipFile

root = Path(sys.argv[1])
with ZipFile(sys.argv[2], "w", compression=ZIP_DEFLATED) as archive:
    for directory, subdirectories, filenames in os.walk(root, followlinks=True):
        subdirectories.sort()
        for filename in sorted(filenames):
            path = Path(directory) / filename
            archive.write(path, path.relative_to(root).as_posix())
PY
    package="$root/build/$filename"
    mv -f "$local_stage/$filename" "$package"
    shasum -a 256 "$package"
    exit
fi

archive="$local_stage/pak.tar.gz"
COPYFILE_DISABLE=1 tar -chzf "$archive" -C "$local_stage" pak
checksum=$(shasum -a 256 "$archive")
candidate=$(device_shell "mktemp -d '$tools/.moonlight-next.XXXXXX'")
case "$candidate" in
    "$tools"/.moonlight-next.[a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9][a-zA-Z0-9])
        remote_stage=$candidate
        ;;
    *) echo 'Unexpected staging path on the handheld.' >&2; exit 1 ;;
esac

device_adb push "$archive" "$remote_stage/pak.tar.gz"
device_shell "set -e
cd '$remote_stage'
printf '%s  %s\\n' '${checksum%% *}' pak.tar.gz | sha256sum -c -
tar -xzf pak.tar.gz
test -x pak/launch.sh
test -x pak/engine.sh
test -x pak/bin/moonlight
test -x pak/bin/moonlight-frontend
if [ '$action' = update ] || { [ '$action' = test-deploy ] && [ -e '$pak' ]; }; then
    installed='$pak'
    if [ '$action' = update ] && [ -e '$preview_pak' ]; then
        if [ -e '$pak' ]; then
            echo 'Both Moonlight Next and Moonlight Preview are installed. Resolve the duplicate before updating.' >&2
            exit 1
        fi
        installed='$preview_pak'
    fi
    test -x \"\$installed/bin/moonlight-frontend\"
    test -r \"\$installed/licenses/apostrophe-license.txt\"
    if pidof moonlight moonlight-frontend >/dev/null; then
        echo 'Exit Moonlight before updating the Pak.' >&2
        exit 1
    fi
    for file in host host-label; do
        if [ -f \"\$installed/\$file\" ]; then cp \"\$installed/\$file\" \"pak/\$file\"; fi
    done
    mv -T \"\$installed\" previous
    if ! mv -nT pak '$pak' || [ -e pak ]; then
        if [ ! -e \"\$installed\" ]; then mv -nT previous \"\$installed\"; fi
        exit 1
    fi
else
    mv -nT pak '$pak'
fi
test ! -e pak"
printf 'Tools → %s is ready.\n' "$product_name"
