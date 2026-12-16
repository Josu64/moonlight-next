#!/bin/sh
set -eu

case "${1:-}" in
    discover)
        exec timeout -k 2 9 ./bin/moonlight discover
        ;;
    status)
        exec timeout -k 1 "${4:-12}" ./bin/moonlight host-status -keydir "$MOONLIGHT_KEYDIR" -port "$3" "$2"
        ;;
    pair)
        exec timeout -k 2 75 ./bin/moonlight pair -keydir "$MOONLIGHT_KEYDIR" -port "$3" -pin "$4" "$2"
        ;;
    list)
        exec timeout -k 1 5 ./bin/moonlight list -keydir "$MOONLIGHT_KEYDIR" -port "$3" "$2"
        ;;
    playback-gain|restore-playback-gain)
        [ "${DEVICE:-}" = rg34xxsp ] && [ "$(cat /proc/asound/card0/id)" = audiocodec ] || exit 1
        export LD_LIBRARY_PATH="${MOONLIGHT_NEXTUI_LIBRARY_PATH:-}"
        output=$(LC_ALL=C timeout -k 1 2 /bin/amixer -c 0 cget 'name=digital volume')
        gain=$(printf '%s\n' "$output" | sed -n 's/^[[:space:]]*: values=\([0-9][0-9]*\)$/\1/p')
        case "$gain" in ''|*[!0-9]*) exit 1 ;; esac
        [ "$gain" -le 63 ] || exit 1
        if [ "$1" = playback-gain ]; then
            printf '%s\n' "$gain"
            exit 0
        fi

        case "${2:-}" in ''|*[!0-9]*) exit 2 ;; esac
        [ "$2" -le 63 ] || exit 2
        # An interrupted ALSA stream can leave the codec at full digital gain.
        if [ "$gain" -eq 63 ] && [ "$2" -ne 63 ]; then
            [ "$(cat /proc/asound/card0/pcm0p/sub0/status)" = closed ] || exit 1
            LC_ALL=C timeout -k 1 2 /bin/amixer -q -c 0 cset 'name=digital volume' "$2"
            printf 'Restored playback gain after interrupted stream to %s.\n' "$2"
        fi
        ;;
    stream|resume)
        unset MOONLIGHT_TEST_SECONDS MOONLIGHT_TEST_TRACE CEDARC_H264_PLUGIN MOONLIGHT_TEST_QUEUED
        case "$6" in 0|1) ;; *) exit 2 ;; esac
        case "$7" in auto|ffmpeg) ;; *) exit 2 ;; esac
        input_before_render=${8:-0}
        case "$input_before_render" in 0|1) ;; *) exit 2 ;; esac
        cedar_upload=${9:-planar}
        case "$cedar_upload" in planar|nv12) ;; *) exit 2 ;; esac
        dedicated_reader=${10:-0}
        case "$dedicated_reader" in 0|1) ;; *) exit 2 ;; esac
        controller_layout=${11:-xbox}
        case "$controller_layout" in xbox|nintendo) ;; *) exit 2 ;; esac
        resolution=${12:-720x480}
        case "$resolution" in *x*) ;; *) exit 2 ;; esac
        for dimension in "${resolution%x*}" "${resolution#*x}"; do
            case "$dimension" in ''|0*|*[!0-9]*|*[13579]) exit 2 ;; esac
            [ "$dimension" -le 65534 ] || exit 2
        done
        scaling=${13:-stretch}
        case "$scaling" in stretch|fit-width|fit-height) ;; *) exit 2 ;; esac
        audio_period=${14:-4096}
        case "$audio_period" in 4096|1024) ;; *) exit 2 ;; esac
        end_on_sleep=${15:-0}
        case "$end_on_sleep" in 0|1) ;; *) exit 2 ;; esac
        fps=${16-60}
        # Auto may request any display refresh in this range.
        case "$fps" in 2[4-9]|[3-5][0-9]|60) ;; *) exit 2 ;; esac
        export SDL_RENDER_VSYNC="$6" MOONLIGHT_CEDAR_UPLOAD=planar
        export MOONLIGHT_INPUT_BEFORE_RENDER="$input_before_render"
        export MOONLIGHT_DEDICATED_READER="$dedicated_reader"
        export MOONLIGHT_CONTROLLER_LAYOUT="$controller_layout"
        export MOONLIGHT_SCALING_MODE="$scaling"
        export MOONLIGHT_AUDIO_PERIOD="$audio_period"
        export MOONLIGHT_END_SESSION_ON_DISCONNECT=1
        export MOONLIGHT_END_SESSION_ON_SLEEP="$end_on_sleep" MOONLIGHT_RESUME_ONLY=0
        if [ "$1" = resume ]; then
            export MOONLIGHT_RESUME_ONLY=1
        fi
        export MOONLIGHT_OVERLAY_APP="$4"
        if [ "$7" = auto ] && [ -r cedar/libawh264.so ]; then
            cedar_dir="$PWD/cedar"
            export CEDARC_H264_PLUGIN="$cedar_dir/libawh264.so"
            export MOONLIGHT_CEDAR_UPLOAD="$cedar_upload"
            export LD_LIBRARY_PATH="$LD_LIBRARY_PATH:$cedar_dir"
            export MOONLIGHT_TEST_QUEUED=1
        fi
        exec ./bin/moonlight stream -verbose -platform sdl -codec h264 \
            -width "${resolution%x*}" -height "${resolution#*x}" -fps "$fps" -bitrate "$5" -nosops \
            -mapping "$XDG_DATA_DIRS/moonlight/gamecontrollerdb.txt" \
            -keydir "$MOONLIGHT_KEYDIR" -port "$3" -app "$4" "$2"
        ;;
    *) exit 2 ;;
esac
