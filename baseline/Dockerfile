FROM docker.io/library/ubuntu@sha256:2926e8e6ef0b816e19849e33ccc728c72b921a428286e6595d52fa92c5716626 AS build

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    binutils ca-certificates cmake g++ gcc git make pkg-config python3 xz-utils \
    libasound2-dev libcurl4-openssl-dev libevdev-dev libexpat1-dev \
    libopus-dev libsdl2-dev libssl-dev libudev-dev uuid-dev \
    && rm -rf /var/lib/apt/lists/*

COPY --from=ffmpeg-source ffmpeg.tar.xz /tmp/ffmpeg.tar.xz

RUN mkdir /ffmpeg && tar -xJf /tmp/ffmpeg.tar.xz -C /ffmpeg --strip-components=1 \
    && cd /ffmpeg && ./configure --prefix=/usr/local --arch=aarch64 --cpu=cortex-a53 \
        --disable-everything --disable-autodetect --disable-programs --disable-doc \
        --disable-avdevice --disable-avfilter --disable-avformat --disable-postproc \
        --disable-swresample --disable-swscale --disable-network --disable-debug \
        --disable-static --enable-shared --enable-decoder=h264 \
    && make -j"$(nproc)" && make install && ldconfig

RUN git init /moonlight && cd /moonlight \
    && git remote add origin https://github.com/moonlight-stream/moonlight-embedded.git \
    && git fetch --depth=1 origin 33142e58ebd576085a076f4ce24881d20b3c4ef5 \
    && git checkout --detach FETCH_HEAD \
    && git submodule update --init --recursive --depth=1

RUN git init /mdns && cd /mdns \
    && git remote add origin https://github.com/mjansson/mdns.git \
    && git fetch --depth=1 origin a569c4759bd47e0f2a7bfc4d4c19620445782806 \
    && git checkout --detach FETCH_HEAD

COPY h700.patch common-video-stats.patch export-runtime.py sdl-check.c discover-mdns.c /nextui/
COPY cedar-stream.patch nv12-upload.patch vsync-test.patch cedar-client.c cedar-client.h /nextui/
COPY latency-trace.patch latency-trace.c latency-trace.h /nextui/
COPY --from=cedar-probe-source tsp-headless.patch /nextui/

RUN git init /cedar && cd /cedar \
    && git remote add origin https://github.com/isalin/moonlight-tsp.git \
    && git fetch --depth=1 origin b36a39c18cc36347e417c5df3f04875f4d9652c8 \
    && git checkout --detach FETCH_HEAD && git apply /nextui/tsp-headless.patch

COPY input-before-render.patch end-session-on-disconnect.patch session-end-timeout.patch host-setup.patch session-summary.patch audio-queue-recovery.patch h700-lid-stream.patch /nextui/

RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends \
    libsdl2-ttf-dev && rm -rf /var/lib/apt/lists/*

COPY stream-overlay.patch stream-overlay.c stream-overlay.h /nextui/
COPY controller-reader.patch controller-reader.c controller-reader.h /nextui/
COPY connection-recovery.patch windows-shortcuts.patch video-scaling.patch stream-stats.patch /nextui/
COPY brightness-chord.patch power-suspend.patch /nextui/
COPY mouse-controls.patch mouse-controls.h /nextui/
COPY client-video-stats.patch /nextui/

RUN cd /moonlight && git apply /nextui/h700.patch \
    && git apply /nextui/cedar-stream.patch \
    && git apply /nextui/nv12-upload.patch \
    && git apply /nextui/vsync-test.patch \
    && git apply /nextui/latency-trace.patch \
    && git apply /nextui/input-before-render.patch \
    && git apply /nextui/end-session-on-disconnect.patch \
    && git apply /nextui/session-end-timeout.patch \
    && git apply /nextui/host-setup.patch \
    && git apply /nextui/session-summary.patch \
    && git apply /nextui/audio-queue-recovery.patch \
    && git apply /nextui/h700-lid-stream.patch \
    && git apply /nextui/stream-overlay.patch \
    && git apply /nextui/controller-reader.patch \
    && git apply /nextui/connection-recovery.patch \
    && git apply /nextui/windows-shortcuts.patch \
    && git apply /nextui/brightness-chord.patch \
    && git apply /nextui/video-scaling.patch \
    && git apply /nextui/stream-stats.patch \
    && git apply /nextui/power-suspend.patch \
    && git apply /nextui/mouse-controls.patch \
    && git apply /nextui/client-video-stats.patch \
    && git -C third_party/moonlight-common-c apply /nextui/common-video-stats.patch \
    && cp /cedar/src/cedar.c /cedar/src/cedar.h /cedar/src/cedar_sync.c /cedar/src/cedar_sync.h \
        /cedar/include/cedarc_abi.h /nextui/cedar-client.c /nextui/cedar-client.h src/video/ \
    && cp /nextui/latency-trace.c /nextui/latency-trace.h src/ \
    && cp /nextui/stream-overlay.c /nextui/stream-overlay.h src/ \
    && cp /nextui/controller-reader.c /nextui/controller-reader.h /nextui/mouse-controls.h src/input/ \
    && cp /nextui/discover-mdns.c libgamestream/discover.c \
    && cp /mdns/mdns.h libgamestream/ \
    && cmake -S . -B /objects -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib \
        -DENABLE_X11=OFF -DENABLE_CEC=OFF -DENABLE_PULSE=OFF \
    && cmake --build /objects -j"$(nproc)" \
    && cmake --install /objects --prefix /runtime \
    && cc -std=c11 -O2 -Wall -Wextra -Werror /nextui/sdl-check.c \
        $(pkg-config --cflags --libs sdl2) -o /runtime/bin/sdl-check \
    && python3 /nextui/export-runtime.py

COPY NOTICE.md /moonlight/Moonlight-Next-NOTICE.md

FROM scratch
COPY --from=build /runtime/ /
