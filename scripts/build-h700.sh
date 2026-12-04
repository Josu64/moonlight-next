#!/bin/sh
set -eu

root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
image=$1
output="$root/build/h700"
mkdir -p "$output"
stage=$(mktemp -d "$output/.build.XXXXXX")
trap 'rm -f "$stage/artifacts.tar" "$stage/moonlight-smoke" "$stage/moonlight-smoke.elf.txt"; rmdir "$stage"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM HUP

# Stream the source and artifacts so Docker does not need access to Documents.
docker run --rm -i --platform linux/arm64 --network none \
    --user "$(id -u):$(id -g)" --workdir /tmp "$image" sh -eu -c '
        export LC_ALL=C
        cd "$(mktemp -d)"
        cat > smoke.c
        "$CC" --sysroot="$SYSROOT" -std=c11 -O2 -Wall -Wextra -Werror \
            -o moonlight-smoke smoke.c
        {
            "$CC" --version | sed -n "1p"
            sha256sum moonlight-smoke
            "${CROSS_COMPILE}readelf" -W -h -l -d -V -n moonlight-smoke
        } > moonlight-smoke.elf.txt
        awk "\
            /Class:.*ELF64/ { class = 1 } \
            /Data:.*little endian/ { endian = 1 } \
            /Machine:.*AArch64/ { machine = 1 } \
            /Requesting program interpreter: \/lib\/ld-linux-aarch64\.so\.1\]/ { loader = 1 } \
            /\(NEEDED\)/ { needed++; if (\$0 !~ /\[libc\.so\.6\]/) unexpected = 1 } \
            /Name: GLIBC_[0-9]/ { \
                split(\$0, fields, \"Name: GLIBC_\"); \
                split(fields[2], v, /[.[:space:]]+/); \
                if (v[1]+0 > 2 || (v[1]+0 == 2 && v[2]+0 > 35)) too_new = 1; \
                versions++; \
            } \
            END { exit !(class && endian && machine && loader && needed == 1 && \
                         !unexpected && versions && !too_new) }" moonlight-smoke.elf.txt ||
            { cat moonlight-smoke.elf.txt >&2; echo "Unexpected H700 smoke ELF ABI." >&2; exit 1; }
        tar -cf - moonlight-smoke moonlight-smoke.elf.txt
    ' < "$root/src/smoke.c" > "$stage/artifacts.tar"

tar -xf "$stage/artifacts.tar" -C "$stage"
mv -f "$stage/moonlight-smoke" "$output/moonlight-smoke"
mv -f "$stage/moonlight-smoke.elf.txt" "$output/moonlight-smoke.elf.txt"
printf '%s\n' 'Built build/h700/moonlight-smoke and verified its ELF ABI.'
