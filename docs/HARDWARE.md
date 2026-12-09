# Hardware inventory

The first hardware inventory ran on the RG34XX-SP on December 2, 2026 over USB ADB. The local capture is `diagnostics/rg34xxsp-2026-12-02.txt`.

| Area | Verified on this unit |
| --- | --- |
| Firmware | Base OS 1.4.0 (`h700`), NextUI `NextUI-20261013-0` at `39a06de`, Linux `4.9.170 aarch64`. The device tree reports `sun50iw9` and an `allwinner,h616` compatibility string. |
| ABI | NextUI, its SDL2 library, and `aplay` have AArch64 ELF headers. The AArch64 loader is `/lib/ld-linux-aarch64.so.1` and reports Ubuntu glibc 2.35. A 32-bit ARM hard-float loader and selected 32-bit libraries are present. |
| Video engine | `/dev/cedar_dev` exists and is owned by root with mode `0600`. No Cedar decoder, VE, or memory-adapter libraries matched in the scanned system, vendor, and NextUI library trees. |
| Framebuffer | `/dev/fb0` reports 720 × 480, 720 × 960 virtual, 32 bpp, 2,880-byte stride, and rotation 0. `fbset` reports red/green/blue/alpha offsets 16/8/0/24, or BGRA byte order in little endian. The mode calculation reports about 59.156 Hz. Physical refresh and page-flip behavior need measurement. |
| Display engine | `/dev/disp` and `/dev/deeplayer` exist. DRM and Sunxi G2D are disabled in the installed kernel config and their device nodes are absent. EGL, GLES, Mali, and NextUI SDL2 are present. |
| Buffers | `/dev/ion` exists. Kernel config enables Sunxi ION, Sunxi IOMMU, and shared DMA buffers. `/dev/dma_heap` is absent. Heap compatibility, DMA-BUF export/import, cache coherency, and buffer retirement need direct tests. |
| V4L2 | `/dev/media0` and 13 Sunxi camera/ISP/scaler subdevices are visible. No `/dev/videoN` decoder endpoint was visible. |
| Input | `ANBERNIC-keys` exposes `event1` and `js0`. Direct keys use `event2` and the power key uses `event0` in this boot. The matching NextUI source maps joystick A/B/X/Y to 0/1/3/2, Start/Select to 7/6, and Menu to 8. Verify physical events and use device identity when opening input. [Installed NextUI input mapping](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/workspace/h700/platform/platform.h) |
| Audio | ALSA lists internal codec playback on card 0, device 0, and HDMI playback on card 2, device 0. `libasound.so.2` and NextUI tinyalsa are present. Stereo 48 kHz negotiation and reliable period/buffer sizes need a playback test. |

The ADB shell ran as UID 0. Pak-context access to the root-only device nodes still needs verification. The installed launcher resolves against bundled SDL2/image/ttf, `libmsettings`, tinyalsa, system GLES/Mali, and glibc.

On December 3, 2026, a decoder staged under `/tmp` used the installed Cedar and ION drivers successfully. The same firmware reported the VE version `0x3301000012011`. It produced 720 × 480 8-bit NV12 with a 720-byte stride and correct luma and chroma. Repeated process exits restored the observed ION and CMA totals despite vendor `CdcIonFree` warnings. This was a decode-only USB ADB test. See [the hardware benchmark](BENCHMARKS.md#cedar-hardware-decode).

A live USB-staged Moonlight client also decoded 720 × 480 H.264 through Cedar and presented it with NextUI's Mali SDL GLES2 renderer. The client verified the NV12 picture shape, copied it to an SDL upload frame, and returned the original buffer to Cedar. See [live Cedar measurements](BENCHMARKS.md#cedar-low-delay-output-and-live-streaming).

The headless Cedar probe completed 20 decoder reopen cycles inside a single process and a separate 90-second continuous run. The ION heap totals and descriptor and thread counts returned to baseline after each close. See [the lifecycle soak](BENCHMARKS.md#cedar-buffer-lifecycle-soak).

A separate headless test sent `SIGKILL` to the USB-staged decoder after 600 frames in each of three fresh processes. The observed ION allocation and orphan counts returned to baseline after every exit. A fresh decoder then completed the 120-frame fixture. [Abrupt exit results](BENCHMARKS.md#cedar-abrupt-process-exit)

After a live Desktop engine was killed, the RG34XX-SP's ALSA card 0 `audiocodec` closed PCM playback while the `digital volume` control remained at 63/63. After a second stream ended normally the control read 22/63, and the idle mixer fingerprint matched the pre-test value. The 0.0.12 repeat restored 22/63 immediately after the forced exit, before reconnecting. [Live Desktop crash results](BENCHMARKS.md#live-desktop-engine-crash)

The installed SDL 2.28.5 (`SDL-2.28.5-gd4a7d7503`) Mali video driver and OpenGL ES 2 renderer advertise native NV12. A USB-staged 720 × 480 test uploaded a synthetic color pattern with a 736-byte stride using NV12 and planar YV12. The two ARGB8888 renderer readbacks matched across all 1,382,400 bytes. The test compared renderer output on the installed firmware. [SDL NV12 upload API](https://wiki.libsdl.org/SDL2/SDL_UpdateNVTexture)

The December 4 replay used the same firmware and SDL renderer with 24 Cedar-decoded motion frames. The two upload paths produced byte-identical ARGB8888 readbacks across all 24 frames. The RGB comparison used the production upload pitches of 736/384/384 bytes for planar and 720/720 for NV12. USB ADB confirmed Preview 0.0.17 was installed and its launcher selected planar. [Controlled replay results](BENCHMARKS.md#cedar-nv12-offline-replay)

On December 8, 2026, a USB-staged fixture ran the scaling code from the Moonlight Embedded `33142e5` patch on the RG34XX-SP with NextUI `NextUI-20261013-0` (`39a06de`) and Linux `4.9.170`. Desktop fullscreen requested with a 1280 × 720 stream size gave a 720 × 480 Mali/OpenGL ES 2 output. The fixture uploaded synthetic YV12 frames and checked black bars and crop edges by reading back renderer pixels for all 12 preset and scaling combinations. The staged Pak also started with isolated, empty userdata. The log is under ignored `build/stream-scaling/rg34xxsp-check.log`. [SDL presentation patch](../baseline/video-scaling.patch)

The December 4 live Benchmark 0.2.0 comparison on the same handheld confirmed native NV12 texture upload under queued Cedar streaming. Each mode presented every frame it received in its 60-second pass. The incoming stream ran at about 34 FPS after startup in both passes. [Live Benchmark results](BENCHMARKS.md#live-moonlight-benchmark-nv12-comparison)

After restarting the host and handheld, both upload modes reached roughly 60 incoming and presented FPS for 25 settled seconds on the same firmware. Planar presentation slowed near the end while incoming video held its rate. NV12 instead received fewer frames late in the pass and presented nearly all decoded frames. [Restart comparison](BENCHMARKS.md#repeat-after-restarting-the-pc-and-handheld)

The installed RG34XX-SP launcher exports `DEVICE=rg34xxsp`. With the lid open, `/sys/class/power_supply/axp2202-battery/hallkey` read `1` and accepted an offset-zero read. The three enumerated input devices exposed no switch events. The pinned H700 platform code treats `0` as closed and uses the same file to detect lid changes. The installed NextUI suspend helper uses this path and restores mixer and radio state on wake. A live Moonlight Preview 0.0.10 test confirmed kernel suspend and resume, then a fresh Desktop session with audio and video. [Live lid and wake results](BENCHMARKS.md#rg34xx-sp-lid-close-and-wake) · [Pinned H700 lid handling](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/workspace/h700/platform/platform.c#L689-L712) · [Pinned suspend helper](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/skeleton/SYSTEM/h700/bin/suspend)

The December 5 test also observed kernel suspend and resume with USB ADB attached. The NextUI helper printed a permission warning for `mcu_pwr` and completed the suspend cycle. The frontend reopened and recovered the app list after wake. [Big Picture lid and wake results](BENCHMARKS.md#rg34xx-sp-lid-close-and-wake)

For the Phase 4 software trace, a read-only input probe on the same firmware matched the `ANBERNIC-keys` joystick's button 0 to `BTN_SOUTH` (304) and confirmed that its evdev interface accepts `EVIOCSCLOCKID` with `CLOCK_MONOTONIC`. The trace opens that input device by name.

The December 4 live trace on the same firmware used the Preview 0.0.18 engine with **Input before render** enabled. All 50 scored taps matched decoded video markers without losing SDL input or loop-span records. Kernel event to Moonlight input submission measured 15.737 ms at p95. [Current Preview input baseline](BENCHMARKS.md#current-preview-engine-input-baseline)

On the same firmware, the Preview 0.0.19 dedicated reader opened the real `ANBERNIC-keys` evdev device with the monotonic clock and stopped through its wake pipe. A USB-staged check injected simulated controller events into the input code and verified button and axis mapping, SDL duplicate suppression, Menu and mouse routing, and the overlay End Session action. A separate live 50-tap trace measured 0.545 ms at p95 from the kernel button event to successful Moonlight input submission. [Dedicated reader benchmark](BENCHMARKS.md#dedicated-controller-reader-comparison)

On December 4, 2026, Moonlight Preview 0.0.13 ran on NextUI `NextUI-20261013-0` (`39a06de`), Linux 4.9.170. A USB-staged test compiled the patched Moonlight Embedded `33142e5` stream function with simulated SDL exit reasons and host replies. All eight cases passed, including explicit game and Desktop exits, a host rejection, an unintentional stop, and lid closure. The installed Pak listed four apps from the paired PC.

### Live Steam Big Picture exit

On the same build, the tester streamed Steam Big Picture with Cedar and pressed **L + R + Select + Start**. Paired HTTPS GameStream status polled from the handheld reported `SUNSHINE_SERVER_BUSY` during the stream and `currentgame=0` with `SUNSHINE_SERVER_FREE` afterward. The handheld log recorded acknowledgment from the ENet peer, host confirmation that the session ended, exit status 0, and successful frontend reinitialization. The tester confirmed that audio returned to the PC speakers. Filtered evidence is under `build/phase6/quit-chord-check/`.

### Live Windows shutdown from Steam Big Picture

On December 5, 2026, the tester shut down Windows from Steam Big Picture while streaming to an RG34XX-SP running Base OS 1.5.4, NextUI `NextUI-20261013-0` (`39a06de`), and Linux 4.9.170. The installed Moonlight Next 0.1.0 used patched Moonlight Embedded 2.7.1 (`33142e5`, engine SHA-256 `6882db4fc12ebb28be74f0bdde075f9b1b736be76fcb13993aef134b37d2e594`). The stream requested 720 × 480 H.264 at 60 FPS and 12 Mbps with queued Cedar NV12, VSync off, input before render, and the dedicated controller reader. The host software version was not rechecked in this pass.

The tester saw the last frame hold briefly before the app list returned. The client logged two final video windows with zero received frames, totaling 7.262 seconds through SDL loop exit. It reported an unexpected control disconnect with callback error -1, completed stream cleanup, and exited with status 0. USB ADB sampled the frontend and engine threads about every 2.2 seconds during the transition and remained responsive. The video windows measure time without received frames on the handheld. The Windows shutdown action and visible return to the list were not timestamped. The original persistent freeze remains unreproduced. Local capture files are under ignored `build/host-shutdown/capture-ezx_7_8o/`.

The tester later recalled pressing the local exit chord in the original incident after video stopped on the Windows shutdown screen. After the captured run, he tried Steam Big Picture again from Apps while the PC was off and reported about 15 seconds before the error appeared.

The repeat on December 5 used the same streaming engine and settings with the revised availability-check frontend. This pass included the local exit chord on the frozen Windows shutdown screen. ADB remained responsive. After the streaming threads exited, the engine main thread stayed in an interruptible poll across 66.19 seconds of samples from the Mac. A snapshot taken during the wait matched an engine file descriptor to a TCP connection in `SYN_SENT` on the host's GameStream HTTPS port 47984. The engine exited on its own with status 20, which identifies a failed host session-end request. The capture is under ignored `build/host-shutdown/capture-bh8wkfxb/`.

The post-fix pass repeated the shutdown and chord on the same firmware and profile using Moonlight Next 0.1.0 with the bounded GameStream library (SHA-256 `29320a2f3602982e43f563aa4907c48cc1e105c57c937ee511015a1d5e141a17`). ADB sampled sockets about every 250 ms. The first sample showing the engine's connection to HTTPS port 47984 in `SYN_SENT` and the first sample after engine exit were 3.06 seconds apart, using the handheld's uptime. The engine reported failed host cleanup and exited with status 20. The tester saw **Checking PC** and then **PC is unavailable**. He confirmed the handheld returned to the saved PC list, and a framebuffer read confirmed the screen. The capture is under ignored `build/host-shutdown/capture-63_p6t19/`.

### Live Wi-Fi dropout and recovery

The December 5 Wi-Fi dropout on Moonlight Next `35bfadd` returned from the engine to Moonlight's retry screen. When Wi-Fi was back in range, the handheld reached the host over WLAN while its paired app-list request timed out. Recovery after the host restart was checked separately. [Live Wi-Fi recovery results](BENCHMARKS.md#wi-fi-dropout-and-app-list-recovery)

### Live stream overlay

On December 4, 2026, a USB ADB probe opened the built-in `ANBERNIC-keys` controller on NextUI `NextUI-20261013-0` (`39a06de`). The installed SDL 2.28.5 mapping exposed Guide as button 8, Start as button 7, R3 as button 10, and the right trigger as an axis. A separate on-device test used the patched Moonlight Embedded `33142e5` overlay and input code with a software renderer and simulated controller and host input. It verified compositing over changing frames, suppressing menu and chord input, mouse routing, keyboard events, and the explicit end-session action.

In the live 0.0.14 Desktop run on the same firmware, the tester confirmed picture and audio continued under the menu, mouse clicks and keyboard input worked, and **End Session** closed the stream. The stream requested 720 × 480 at 60 FPS and 8 Mbps with queued Cedar, planar upload, VSync off, and input before render. The engine summary recorded 2,353 presented frames in 118.75 seconds with zero drops, queue overflows, or render errors. After exit, paired HTTPS GameStream status reported `currentgame=0` and `SUNSHINE_SERVER_FREE`. Filtered evidence is under `build/phase6/stream-overlay/`.

An on-device test of 0.0.15 with simulated input verified that the right stick generates pointer movement while the left stick continues to send gamepad input. It also verified **R1** left-click and **R2** right-click.

In the live 0.0.15 Desktop check on December 4, 2026, the tester confirmed right-stick pointer movement, **R1** left-click, and **R2** right-click on Windows. The handheld used the same firmware and stream settings as the 0.0.14 run. The engine log recorded 2,751 presented frames in 98.45 seconds with zero drops or render errors. The engine exited with status 0, and paired HTTPS GameStream status confirmed the host returned to idle. Filtered evidence is in `build/phase6/stream-overlay/right-stick-live.log` and `right-stick-live-after.log` in the same directory.

On the same firmware, SDL 2.28.5 reported an unknown battery percentage while the AXP2202 capacity read 100%. The 0.0.16 overlay falls back to that H700 reading. A USB-staged test used the patched Moonlight Embedded `33142e5` overlay with the installed NextUI font and an SDL software renderer at 720 × 480. It displayed the clock and 100% battery and verified that Left and Right change Mouse Mode in the menu and that one confirm press on **End Session** returns the stream quit action. The test render and log are under `build/phase6/stream-overlay/`.

The tester reviewed the refreshed layout live and reported that pressing **A** to exit the Mouse Mode row reversed the value selected with the D-pad. An on-device simulated input check on the same firmware verified that 0.0.17 preserves both **On** and **Off** when exiting with **A**.

On December 4, 2026, the 0.0.27 USB-staged check on NextUI `39a06de` used the patched Moonlight Embedded `33142e5` input handlers with simulated SDL and evdev events. It counted relative pointer deltas over 20 fixed updates. A stick position that produced 20 pixels at the original speed produced 11 at Medium and 5 at Slow. Fast matched the original at full deflection. A fresh process with a different app label loaded the saved Slow preference, and an invalid file fell back to Medium. The filtered log and menu render are in `build/phase6/mouse-speed/`.

On December 5, 2026, an on-device 0.1.3 fixture exercised the M-button keyboard shortcuts on NextUI `39a06de`. It fed simulated SDL and evdev events into the patched Moonlight Embedded `33142e5` handlers and recorded keyboard and gamepad submissions. Both paths produced one Tab pair per L2 press, released Alt with M or during input cleanup, and sent one Windows-key tap for **M + Select**. The fixture also verified ordinary L2 and Select input and the existing Guide chord. The log is under ignored `build/windows-shortcuts/`.

The live Moonlight Next 0.1.3 test used the same RG34XX-SP firmware with the dedicated evdev reader and a 720 × 480 stream. The tester confirmed that **M + Select** opened Windows Start and that holding **M** through two **L2** taps moved through the switcher and selected the highlighted window on release. The handheld log confirms the reader and stream configuration. The Windows UI results are from the tester's observation. The capture is under ignored `build/host-shutdown/capture-wdq9ztvh/`.

## NextUI paths

- ADB sees `/mnt/SDCARD` as a symlink to `/mnt/sdcard`, mounted from this unit's firmware data partition. The streaming Pak installs at `/mnt/SDCARD/Tools/h700/Moonlight Next.pak`. `Moonlight.pak` is the Phase 1 smoke test.
- The matching H700 launcher exports `PLATFORM`, `SDCARD_PATH`, `SYSTEM_PATH`, `USERDATA_PATH`, `SHARED_USERDATA_PATH`, and `LOGS_PATH`. The probe verified the expected H700 userdata and log directories. The live environment and access from a launched Moonlight Pak remain a Phase 1 check. [H700 launcher](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/skeleton/SYSTEM/h700/paks/MinUI.pak/launch.sh)
- Report Pak 0.11.0 is installed. Its launcher writes `/mnt/SDCARD/report.txt` when opened from **Tools → Report**. That file was absent during the probe. The project probe collects the scoped engineering inventory directly over USB.
