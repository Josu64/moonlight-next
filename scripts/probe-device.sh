#!/bin/sh
# Run read-only H700 checks over ADB. The report is written to stdout.
set -eu

if [ "$#" -ne 0 ]; then
    printf 'Usage: %s\nSet ADB to an alternate executable or ADB_SERIAL to select a device.\n' "$0" >&2
    exit 2
fi

# shellcheck source=scripts/adb-target.sh
. "$(dirname -- "$0")/adb-target.sh"
find_adb
require_target

run_section() {
    # BaseOS uses the legacy PTY-only ADB shell. Keep each command below its
    # transport limit, strip PTY carriage returns and check a completion marker
    # because the legacy transport does not propagate remote exit status.
    marker=MOONLIGHT_PROBE_COMPLETE
    command=$(cat)
    if ! reply=$(device_adb shell "export LC_ALL=C TERM=dumb
$command
printf '\n%s\n' '$marker'"); then
        printf 'ADB failed during %s.\n' "$1" >&2
        exit 1
    fi
    reply=$(printf '%s\n' "$reply" | tr -d '\r')
    if [ "$(printf '%s\n' "$reply" | tail -n 1)" != "$marker" ]; then
        printf 'Incomplete handheld response during %s.\n' "$1" >&2
        printf '%s\n' "$reply" >&2
        exit 1
    fi
    printf '\n## %s\n' "$1"
    printf '%s\n' "$reply" | sed '$d'
}

printf 'NextUI H700 hardware probe\nCollected %s UTC\n' "$(date -u '+%Y-%m-%d %H:%M:%S')"

run_section "System and userspace" <<'DEVICE'
sd=/mnt/SDCARD
system=$sd/.system/h700
if [ ! -d "$system" ]; then
    echo 'Could not find the NextUI H700 system directory at /mnt/SDCARD/.system/h700.'
    exit 1
fi
uname -smr
for name in model compatible; do
    item=/proc/device-tree/$name
    if [ -r "$item" ]; then
        printf '%s: ' "$name"
        tr '\000' ' ' <"$item"
        printf '\n'
    fi
done
if [ -r /etc/os-release ]; then
    awk -F= '/^(NAME|ID|PRETTY_NAME|VERSION_ID|BUILD_ID)=/ {print}' /etc/os-release
fi
if [ -r "$sd/.system/version.txt" ]; then
    awk '/^NextUI-[0-9-]+$/ || /^[a-f0-9]+$/ {print}' "$sd/.system/version.txt"
fi
printf 'ADB shell UID: '
id -u
if [ -x /lib/ld-linux-aarch64.so.1 ]; then
    /lib/ld-linux-aarch64.so.1 --version | sed -n '1p'
fi
for file in /bin/busybox /bin/aplay /lib/ld-linux-aarch64.so.1 /lib/ld-linux-armhf.so.3 \
            "$system/bin/nextui.elf" "$system/lib/libSDL2-2.0.so.0"; do
    if [ -f "$file" ]; then
        printf '%s (ELF header, first 20 bytes)\n' "$file"
        od -An -t x1 -N 20 "$file"
    fi
done
if [ -x /lib/ld-linux-aarch64.so.1 ] && [ -f "$system/bin/nextui.elf" ]; then
    printf 'NextUI dynamic dependencies:\n'
    LD_LIBRARY_PATH="$system/lib" /lib/ld-linux-aarch64.so.1 --list "$system/bin/nextui.elf" 2>&1 |
        sed -E 's/ \(0x[0-9a-fA-F]+\)$//'
fi
ls -ld --color=never "$sd" "$system" "$sd/Tools/h700" "$sd/.userdata/h700" "$sd/.userdata/h700/logs" 2>/dev/null
awk '$2 == "/mnt/sdcard" || $2 == "/usr/lib" {print $1, $2, $3, $4}' /proc/mounts
if [ -f "$sd/report.txt" ]; then
    echo 'Report Pak output present at /mnt/SDCARD/report.txt'
else
    echo 'Report Pak output absent'
fi
DEVICE

run_section "Video, display and memory" <<'DEVICE'
for path in /dev/cedar_dev /dev/disp /dev/deeplayer /dev/deinterlace /dev/fb0 /dev/mali0 \
            /dev/ion /dev/dma_heap /dev/g2d /dev/dri /dev/media* /dev/video* /dev/v4l-subdev*; do
    case "$path" in
        *\*) printf 'no matches: %s\n' "$path"; continue ;;
    esac
    if [ -e "$path" ]; then
        ls -ld --color=never "$path"
    else
        printf 'absent: %s\n' "$path"
    fi
done
for entry in /sys/class/video4linux/*/name; do
    if [ -r "$entry" ]; then
        printf '%s: ' "$entry"
        cat "$entry"
    fi
done
if [ -r /proc/config.gz ]; then
    printf '\nMatching kernel config flags:\n'
    zcat /proc/config.gz | awk '/^(# )?CONFIG_(COMPAT|DRM|DMA_SHARED_BUFFER|DMA_HEAPS?|ION(_[A-Z_]+)?|SUNXI_(G2D|DISP[A-Z0-9_]*|CEDAR[A-Z0-9_]*|VE[A-Z0-9_]*|IOMMU)|VIDEO_(SUNXI[A-Z0-9_]*|DEV|V4L2[A-Z0-9_]*)|CEDAR[A-Z0-9_]*|FB_SUNXI[A-Z0-9_]*)[= ]/'
else
    echo '/proc/config.gz unavailable'
fi
for key in modes virtual_size bits_per_pixel stride rotate; do
    entry=/sys/class/graphics/fb0/$key
    if [ -r "$entry" ]; then
        printf 'fb0 %s: ' "$key"
        cat "$entry"
    fi
done
if command -v fbset >/dev/null 2>&1; then
    fbset
fi
printf 'Matching userspace libraries in system, vendor and NextUI runtime directories:\n'
for dir in /usr/lib /usr/lib32 /mnt/vendor /mnt/system /mnt/SDCARD/.system/h700/lib; do
    if [ -d "$dir" ]; then
        find "$dir" -maxdepth 4 \( -type f -o -type l \)
    fi
done | sort -u |
    awk -F / 'tolower($NF) ~ /^lib(.*cedar|vdec|venc|videoengine|ve\.so|memadapter|cdc_|sbm|awm|ion|drm|g2d|sdl2|asound|tinyalsa|egl|gles|mali)/' ||
    exit 1
DEVICE

run_section "Built-in input and ALSA" <<'DEVICE'
if [ -r /proc/bus/input/devices ]; then
    awk '/^N: / {builtin = ($0 ~ /Name="(ANBERNIC-keys|axp[0-9]+-pek|dierct-keys-polled|direct-keys-polled)"/)}
         builtin && /^[NHB]: / {print}' /proc/bus/input/devices
fi
for item in /proc/asound/cards /proc/asound/pcm; do
    if [ -r "$item" ]; then
        printf '%s\n' "$item"
        cat "$item"
    fi
done
if command -v aplay >/dev/null 2>&1; then
    aplay -l
fi
DEVICE
