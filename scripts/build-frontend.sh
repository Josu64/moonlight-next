#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
revision=5ed3f74abc89c94848afa08b77d416ee544b1571
source="$root/build/sources/apostrophe"
output="$root/build/phase5"
mkdir -p "$source" "$output"
if [ ! -d "$source/.git" ]; then
    git init -q "$source"
fi
if ! git -C "$source" cat-file -e "$revision^{commit}" 2>/dev/null; then
    git -C "$source" fetch --depth=1 https://github.com/Helaas/Apostrophe.git "$revision"
fi

stage=$(mktemp -d "$output/.frontend.XXXXXX")
trap 'rm -rf "$stage"' EXIT
git -C "$source" archive -o "$stage/apostrophe.tar" "$revision" include LICENSE
tar -xf "$stage/apostrophe.tar" -C "$stage"
patch -d "$stage" -p1 -F 0 -s < "$root/phase5/apostrophe-options-subtitle.patch"
patch -d "$stage" -p1 -F 0 -s < "$root/phase5/apostrophe-frontend-controls.patch"
cp "$root/src/frontend.c" "$root/src/frontend-hosts.c" "$root/src/frontend-hosts.h" "$stage/"
cp "$root/baseline/mouse-controls.h" "$stage/"

if [ "$1" = mac ]; then
    if ! pkg-config --exists sdl2 SDL2_ttf SDL2_image; then
        echo 'The macOS preview requires SDL2, SDL2_ttf, and SDL2_image.' >&2
        exit 1
    fi
    cc -std=gnu11 -O2 -Wall -Wextra -Werror -DPLATFORM_MAC -isystem "$stage/include" \
        $(pkg-config --cflags sdl2 SDL2_ttf SDL2_image) "$stage/frontend.c" "$stage/frontend-hosts.c" \
        $(pkg-config --libs sdl2 SDL2_ttf SDL2_image) -lm -pthread \
        -o "$stage/moonlight-preview"
    mv -f "$stage/moonlight-preview" "$output/moonlight-preview"
    exit
fi

tar -cf "$stage/source.tar" -C "$stage" frontend.c frontend-hosts.c frontend-hosts.h mouse-controls.h include
docker run --rm -i --platform linux/arm64 --network none \
    --user "$(id -u):$(id -g)" --workdir /tmp "$1" sh -eu -c '
        export LC_ALL=C
        cd "$(mktemp -d)"
        tar -xf -
        "$CC" --sysroot="$SYSROOT" -std=gnu11 -O2 -Wall -Wextra -Werror \
            -DPLATFORM_NEXTUI -isystem include -isystem "$SYSROOT/usr/include/SDL2" \
            -o moonlight-frontend frontend.c frontend-hosts.c -lSDL2 -lSDL2_ttf -lSDL2_image -ldl -lm -pthread
        "${CROSS_COMPILE}readelf" -W -h -l -d -V moonlight-frontend > moonlight-frontend.elf.txt
        grep -q "Machine:.*AArch64" moonlight-frontend.elf.txt
        grep -q "program interpreter: /lib/ld-linux-aarch64.so.1" moonlight-frontend.elf.txt
        awk "/Name: GLIBC_[0-9]/ {
            split(\$0, fields, \"Name: GLIBC_\"); split(fields[2], v, /[.[:space:]]+/);
            if (v[1]+0 > 2 || (v[1]+0 == 2 && v[2]+0 > 35)) exit 1
        }" moonlight-frontend.elf.txt
        tar -cf - moonlight-frontend moonlight-frontend.elf.txt
    ' < "$stage/source.tar" > "$stage/frontend.tar"

tar -xf "$stage/frontend.tar" -C "$stage"
mv -f "$stage/moonlight-frontend" "$stage/moonlight-frontend.elf.txt" "$output/"
mv -f "$stage/LICENSE" "$output/apostrophe-license.txt"
printf '%s\n' 'Built the H700 frontend and verified its ELF ABI.'
