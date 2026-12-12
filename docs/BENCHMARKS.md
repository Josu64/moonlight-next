# Benchmark methodology

Phase 0 captured framebuffer geometry and the mode reported by fbdev. The tests below measure decoder and renderer throughput and estimate end-to-end latency. Physical panel refresh still needs direct measurement.

## Decode and presentation

Use a fixed 720 × 480 H.264 8-bit 4:2:0 elementary stream with known frame count, color metadata, and software-decoded checksums. Keep the clip checksum and generate a low-delay sample without B frames for the primary test. Log device firmware, engine revision, backend and runtime versions, and fixture identity.

Use monotonic timestamps for submission, decoded frame availability, presentation submission, and a measured presentation event, when the chosen interface exposes one. Report median, p95, p99, presented FPS, drops by stage, queue depth, CPU, and thermal behavior for the same workload. Log the source of the refresh estimate and confirm panel cadence separately.

Compare identical frames and settings across software and Cedar decode, then compare presentation strategies in a separate experiment. Add sustained sessions once repeatable short tests pass.

## Streaming and end-to-end latency

Record codec, bitrate, actual negotiated mode, host encoder, network RTT and jitter, host drops, client drops, audio buffer depth, and underruns. Track software timestamps as stage measurements. For input-to-photon, film a visible input marker and the handheld response in the same high-speed recording. Report camera frame period, sample count, and the latency distribution.

### Button-to-screen baseline

Open [the controller latency fixture](../phase4/controller-latency.html) as a local HTML file in the Windows browser. Start the stream, move the browser onto the Sunshine virtual display, and click **Start fullscreen**. Keep the browser focused. Tap the handheld's A button once to bind it and release it when prompted. The binding press leaves the trial counter at zero. Subsequent rising edges produce a white flash and increment the trial counter. A small marker continues to move at a target of 60 updates per second to keep the capture active between trials.

Run Cedar and FFmpeg with queued delivery on the same 720 × 480, 60 FPS, H.264, 8 Mbps stream. Keep display mode, browser, handheld brightness, and camera position consistent. Use slow motion at 240 FPS if available. Frame the handheld so the A button and the same area of the flash target are both visible. Record distinct taps about one second apart. Aim for about 20 clean trials per mode. Reload the fixture between modes to start a fresh count.

For each trial, use the first camera frame where the A button visibly moves down and the first frame where the chosen part of the handheld screen flashes. Keep that scoring convention for both modes and omit trials where either event is obscured. Record frame indices as `backend,press_frame,flash_frame` in a CSV and run `python3 scripts/analyze-latency.py path/to/trials.csv --camera-fps 240` with the actual capture rate. The frame period is the measurement granularity. The **Save events** button appears after exiting fullscreen and exports browser poll timestamps for trial identification. The camera provides the physical latency measurement.

#### December 3, 2026 camera comparison

Both passes ran on the RG34XX-SP with NextUI `NextUI-20261013-0` at `39a06de`, Moonlight Embedded 2.7.1, the local Windows controller latency fixture, and queued delivery at 720 × 480, 60 FPS, and 8 Mbps H.264. The Cedar pass used the low-delay mode and pinned TrimUI runtime described below. The software pass used FFmpeg 6.1.6. Both used the existing SDL presentation path.

The Galaxy Z Flip7 recordings report 240 FPS capture and play back at about 29.97 FPS. Each captured frame represents 4.17 ms of real time. A finger covered part of the button cap, so the timing start was the audible down-click aligned to the camera frame timestamps. The end was the first frame where the same central screen region crossed the flash threshold. Each clip had 21 distinct clicks followed by 21 flashes. Varying the luminance threshold moved detected onsets by at most one captured frame across thresholds that detected all 21 flashes in both clips. Varying the audio threshold moved the median by at most one captured frame.

| Decoder | Taps | Median | p95 | Range |
| --- | ---: | ---: | ---: | ---: |
| Cedar | 21 | 150 ms | 179 ms | 117–188 ms |
| FFmpeg | 21 | 150 ms | 171 ms | 117–183 ms |

The click-to-screen estimates use the mechanical click as a proxy for electrical actuation. Camera audio/video synchronization and LCD scanout at the chosen patch can shift the absolute estimate. The medians match in this comparison. The p95 values are the second-slowest tap in each pass and differ by two camera frames. Each decoder had one pass, so the difference in the tail needs a repeat to establish whether it persists.

The local scores are in `build/phase4/scoring/latency-trials.csv`. The scoring pass used the first sharp click transient in the window 60 to 16 camera frames before each flash, with its audio binned by the video timestamps. It used mean grayscale luma above 105 on a 0–255 scale in a 48 × 18 central screen region at 216 × 384 for the flash. The reported values come from `scripts/analyze-latency.py` at 240 FPS.

Client stream logs from the same sessions reported these stage measurements.

| Decoder | Median incoming FPS after the first 10 seconds | Decode callback mean | Decode callback p95 bucket | Sequence gaps / queue overflows / render errors |
| --- | --- | --- | --- | --- |
| Cedar | 59.96 | 5.94 ms | 7 ms | 0 / 0 / 0 |
| FFmpeg | 59.96 | 4.90 ms | 6 ms | 0 / 0 / 0 |

The Cedar callback includes converting and copying the decoded picture into the SDL upload format. Its timing covers one stage of the end-to-end measurement.

#### Cedar planar and NV12 upload comparison

December 3, 2026. The RG34XX-SP ran NextUI `NextUI-20261013-0` at `39a06de` and its SDL 2.28.5 Mali/OpenGL ES 2 renderer. Both passes used Moonlight Embedded 2.7.1 with the pinned TrimUI v1.1.1 Cedar runtime, low-delay H.264, queued delivery, and the 720 × 480, 60 FPS, 8 Mbps request. The planar pass split Cedar's interleaved chroma into U and V planes. The NV12 pass kept chroma interleaved and used packed 720-byte rows for the native SDL upload. Both modes copied each decoded picture into a refcounted frame and returned the Cedar buffer before handoff.

| Cedar upload | Session | Decoded / submitted to SDL | Mean decode callback | Mean texture upload | Texture upload p95 bucket | Queue overflows / sequence gaps / render errors |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Planar YUV420 | 120 s | 4,648 / 4,622 | 6.12 ms | 2.58 ms | 3.5 ms | 0 / 0 / 0 |
| Native NV12 | 150 s | 8,518 / 8,466 | 6.18 ms | 2.64 ms | 3.7 ms | 0 / 0 / 0 |

Both passes received about 60 FPS during continuous fixture motion. The stage timings include the whole session and its periods of slower desktop capture. Raw stream logs are in `build/phase4/cedar-planar-repeat-stream.log` and `build/phase4/cedar-nv12-latency-stream.log`.

The two original Galaxy Z Flip7 clips report 240 FPS capture. The scoring used the same click-to-screen method as the first baseline, with the click aligned to video timestamps and the first threshold crossing in the central screen patch. The planar recording had 22 clear clicks and flashes and the NV12 recording had 24. Varying the flash threshold from 65 to 145 on a 0–255 scale moved individual onsets by at most one frame, and varying the audio threshold from 15 to 30 left both medians unchanged.

| Cedar upload | Taps | Median | p95 | Range |
| --- | ---: | ---: | ---: | ---: |
| Planar YUV420 | 22 | 139.6 ms | 170.8 ms | 79.2–179.2 ms |
| Native NV12 | 24 | 141.7 ms | 183.3 ms | 112.5–187.5 ms |

The matched runs differed by 2.1 ms at the median, about half of one camera frame. The NV12 median was below the original 150 ms Cedar result, and the new planar run showed a similar decrease. The test found no measurable median latency gain from NV12. The p95 values reflect the second-slowest tap in each recording, with one run per mode. The local scores are in `build/phase4/scoring/Cedar-planar-repeat/trials.csv` and `build/phase4/scoring/Cedar-NV12/trials.csv`.

#### Cedar NV12 offline replay

On December 4, 2026, a USB-staged probe ran on the RG34XX-SP with NextUI `NextUI-20261013-0` (`39a06de`), Linux 4.9.170, Preview 0.0.17, and the installed SDL 2.28.5 (`SDL-2.28.5-gd4a7d7503`) Mali/OpenGL ES 2 renderer. The probe used the production Cedar picture copy and upload pitches from project revision `8732cdb`, built with the pinned Moonlight Embedded 2.7.1 (`33142e5`) and FFmpeg 6.1.6 headers. The renderer flag and observed swap interval were both 0. All 24 replay frames came from the earlier Cedar decode of the 720 × 480 H.264 motion fixture. The packed replay had SHA-256 `f4d69fe7954fabab658565396479a672a7fd721ebde09f46722f0cf1fc125d1b` and its two RGB renderer readbacks matched byte for byte on each frame.

Each run used eight counterbalanced blocks at a target 60 FPS, with 60 warmup frames and 240 timed frames per block. The repeat reversed the order. Both paths replayed the same frame sequence. Monotonic wall time measures copy, upload, draw/present, and the entire span from the start of the copy through SDL present return. CPU time covers the calling thread in that span. The table reports median / p95 milliseconds across 960 timed frames per format in each run.

| Stage | Planar-first run, planar | Planar-first run, NV12 | NV12-first run, planar | NV12-first run, NV12 |
| --- | ---: | ---: | ---: | ---: |
| Copy and chroma preparation | 1.802 / 1.982 | 1.013 / 1.163 | 1.815 / 2.033 | 1.001 / 1.149 |
| Texture upload | 2.150 / 2.471 | 1.672 / 1.943 | 2.127 / 2.440 | 1.657 / 1.907 |
| Draw through present return | 12.672 / 13.193 | 13.995 / 14.400 | 12.737 / 13.170 | 13.936 / 14.336 |
| Copy through present return | 16.691 / 17.073 | 16.720 / 17.029 | 16.720 / 17.020 | 16.690 / 16.996 |
| Calling thread CPU | 4.859 / 5.097 | 3.572 / 3.763 | 4.871 / 5.090 | 3.532 / 3.743 |

NV12 saved 1.29–1.34 ms of median thread CPU per frame. The longer draw/present interval offset the faster copy and upload in the wall-clock timings. The first block in each run had a lower total median, regardless of which format ran first. Subsequent block medians ranged from 16.711–16.732 ms. The replay uses predecoded frames and a single calling thread. A live session's decode contention, presentation timing, and physical display response remain unmeasured by this probe.

The local probe source, commands, device metadata, and frame timings are under ignored `build/nv12-retest/`. Run `rtk proxy python3 build/nv12-retest/summarize.py planar-first.csv` for the first run and `rtk proxy python3 build/nv12-retest/summarize.py` for the reversed run.

#### Live Moonlight Benchmark NV12 comparison

On December 4, 2026, Moonlight Benchmark 0.2.0 ran on the RG34XX-SP with NextUI `NextUI-20261013-0` (`39a06de`), Linux 4.9.170, and the installed SDL 2.28.5 Mali/OpenGL ES 2 renderer. Both passes used engine SHA-256 `950f3da5c9b45f1bd66ae13dceadbcb216b5c66be74c8001510bac20a59e860d`, built from Moonlight Embedded 2.7.1 (`33142e5`), and the verified TrimUI v1.1.1 Cedar runtime. Both requested Desktop at 720 × 480, 60 FPS, and 8 Mbps H.264, with queued Cedar, VSync off (swap interval 0), and input-before-render off. The tester played the same motion fixture fullscreen in each pass. Planar ran first. Each measured video window lasted 60 seconds, and the logs confirmed the requested upload format.

| Metric | Planar YUV420 | NV12 |
| --- | ---: | ---: |
| Client CPU (% of one core, full process) | 40.1 | 31.7 |
| Decode callback mean / p95 bucket (ms) | 2.93 / 3 | 2.59 / 3 |
| Texture upload mean / p95 bucket (ms) | 2.255 / 3.0 | 1.652 / 2.5 |
| Draw and present mean / p95 bucket (ms) | 0.975 / 1.4 | 0.814 / 1.1 |
| Incoming / presented median FPS after 10 s | 33.79 / 33.60 | 34.00 / 33.80 |
| Frames received and presented during the full pass | 1,949 | 1,909 |

Both passes had zero decoded frame drops, sequence gaps, queue overflows, and render errors. Final control-channel RTT estimates were 1 ms in both passes. The CPU figure is user plus system CPU time divided by full client process elapsed time, including startup and teardown. Dividing total CPU time by presented frames gives 13.66 ms per frame for planar and 10.98 ms for NV12. This single A/B shows lower CPU use and faster texture upload with NV12 at about 34 delivered FPS. Neither mode received 58 FPS in any complete window after startup. The browser meter recorded no samples, so the frame rates come from the handheld and the upstream cadence limit remains unlocated. Physical display timing was outside this test.

The client logs, timing metadata, and comparison report are under ignored `build/benchmark/nv12-ab/live.7EWzOW/`.

##### Repeat after restarting the PC and handheld

On December 4, 2026, the tester restarted both systems and repeated the same Benchmark 0.2.0 passes, planar first. The RG34XX-SP firmware, engine hash, renderer, and requested stream settings matched the first live comparison. Both passes reached about 60 incoming FPS soon after startup. The browser meter recorded no samples. The following rates and counts come from the handheld.

| Metric | Planar YUV420 | NV12 |
| --- | ---: | ---: |
| Median incoming / presented FPS, seconds 10–35 | 59.76 / 59.56 | 59.96 / 59.76 |
| Decoded frames dropped, seconds 10–35 | 3 | 8 |
| Complete five-second windows after 10 s with at least 58 incoming FPS | 9/9 | 5/9 |
| Frames received / presented, whole pass | 3,491 / 3,312 | 3,140 / 3,131 |
| Decoded frames dropped, whole pass | 178 | 9 |
| Client CPU (% of one core, whole process) | 52.3 | 51.6 |
| Texture upload mean / p95 bucket (ms) | 2.374 / 3.2 | 2.407 / 3.4 |
| Draw and present mean / p95 bucket (ms) | 8.687 / 29.4 | 8.437 / 14.4 |

The planar pass still received about 60 FPS in the last two windows, while presentation fell to 54.37 and 29.78 FPS. Those windows account for 174 of the 178 decoded-frame drops. During the NV12 pass, incoming video fell to 26.60 FPS in one late window, and presentation followed the incoming rate there. Incoming recovered to 59.77 FPS in the final partial window. Both passes reported zero sequence gaps, video queue overflows, and render errors. The first 25 settled seconds had similar throughput and few drops in both modes. The different late-run conditions prevent attributing the full-pass drop difference to texture format, and full-process CPU and texture upload showed no clear improvement in this pair. The test leaves the causes of both slowdowns unresolved.

The timing metadata, client logs, and comparison report are under ignored `build/benchmark/nv12-ab/reboot.PxpAFE/`.

#### Cedar VSync comparison

December 3, 2026. Both 150-second passes used the same RG34XX-SP firmware, Moonlight Embedded 2.7.1, low-delay Cedar runtime, and queued 720 × 480, 60 FPS, 8 Mbps H.264 settings as the upload comparison above. Both used planar upload, the `mali / opengles2` renderer, and the same Windows controller fixture. SDL reported hint, renderer flag, and swap interval all at 1 for the on pass and all at 0 for the off pass.

| VSync | Taps | Click-to-screen median | Click-to-screen p95 | Range |
| --- | ---: | ---: | ---: | ---: |
| On | 22 | 150.0 ms | 183.3 ms | 104.2–191.7 ms |
| Off | 20 | 150.0 ms | 166.7 ms | 104.2–175.0 ms |

Both Galaxy Z Flip7 clips reported 240 FPS capture. The camera framed the handheld at different heights, so the flash was scored at the center of the physical screen in each clip. The first sharp button click was aligned to the camera timestamps as in the earlier comparison. One off-pass flash was excluded because there was no clear click. Across flash luminance thresholds of 65–145 on a 0–255 scale, the measured medians stayed within one camera frame of the reported values. The p95 difference ranged from 12.5 to 16.7 ms with those thresholds. Each p95 is determined by the second-slowest scored tap in one recording. The local scored frames are in `build/phase4/scoring/VSync-on-centered/trials.csv` and `build/phase4/scoring/VSync-off-centered/trials.csv`.

| VSync | Median incoming / presented FPS in steady windows | Mean render copy and present | Render copy and present p95 bucket | Queue overflows / sequence gaps / render errors |
| --- | ---: | ---: | ---: | ---: |
| On | 60.00 / 59.18 | 8.39 ms | 14.9 ms | 1 / 28 / 0 |
| Off | 59.99 / 59.38 | 7.21 ms | 14.8 ms | 0 / 0 / 0 |

The rates use five-second windows with 58–61 incoming FPS, covering 17 windows with VSync on and 11 with it off. Call timings and errors cover the full sessions. The on pass had sequence gaps in the 10–15 s and 125–130 s windows, and a queue overflow in the latter window. The off pass had a lower estimated control-channel RTT at exit, 2 ms versus 6 ms. The two passes show the same median click-to-screen delay. The tail difference needs repeat runs to distinguish the VSync setting from run-to-run variation. The raw logs are `build/phase4/cedar-vsync-on-stream.log` and `build/phase4/cedar-vsync-off-stream.log`.

#### Software latency trace

Each flash in the tracing fixture carries its trial number as a two-row luma marker. The queued Cedar client reads the marker from the returned frame and records the first frame with that ID to reach SDL present. The analyzer pairs that frame with a unique successful gamepad button submission in the preceding 500 ms. The trace captures controller and evdev button codes so it can follow the button the fixture binds through the installed mapping. Taps are spaced about one second apart so an ignored or missed press cannot shift later matches. The binding press produces no marker. The browser export uses trial IDs for correspondence and measures durations within the browser clock.

The timings cover kernel input to SDL dispatch, input admission, first video packet, frame assembly, decode queue wait, the Cedar callback through copy, render queue wait, texture upload, and the render/present call. The portion between input admission and first packet includes input transport, host input handling and capture wait, host processing, and return transit. The reported host processing duration accounts for part of that interval when present. The remainder combines the unmeasured stages on both machines. The last software timestamp is the return from SDL present. The camera baseline additionally measured light from the panel.

On December 3, 2026, the ARM64 build loaded on the RG34XX-SP under NextUI `NextUI-20261013-0` at `39a06de`. In an unattended five-frame H.264 replay on the handheld, the pinned Cedar runtime decoded two distinct valid trial markers, a corrupted marker, and two blank frames. The tracer recognized the two valid IDs and ignored the three other frames.

The first Windows pass exported 30 taps at a median browser polling interval of 16.67 ms. Its export had software markers disabled, and the original A-only input filter emitted no per-press trace records. It produced no matched latency intervals. The updated fixture enables markers automatically and the client logs submitted button presses independent of the SDL button mapping. The original stream log is `build/phase4/cedar-latency-trace-initial.log`.

The corrected 140-second run used Moonlight Embedded 2.7.1 at `33142e5`, the pinned TrimUI v1.1.1 Cedar runtime, queued 720 × 480, 60 FPS, 8 Mbps H.264, planar upload, and VSync off (SDL swap interval 0). All 30 browser trials matched a unique input and the first presented video frame for that trial. The remaining press was the binding tap. All presses used evdev key 304 and SDL controller button 1. The six complete video windows between the first and last trial had 59.76–60.18 FPS incoming. The full session had zero sequence gaps, queue overflows, or render errors.

| Interval | Median | p95 |
| --- | ---: | ---: |
| Linux input event to SDL dispatch | 14.68 ms | 49.37 ms |
| SDL input submission call | 0.04 ms | 0.67 ms |
| Input admitted to first video packet | 49.17 ms | 68.98 ms |
| Host-reported processing within that interval | 0.90 ms | 0.90 ms |
| First packet to SDL present return | 23.50 ms | 36.73 ms |
| Cedar decode callback and copy within that interval | 5.84 ms | 8.00 ms |
| Linux input event to SDL present return | 89.26 ms | 134.82 ms |

The browser recorded a 16.66 ms median interval between polls on trial frames and a 0 ms median from reading Gamepad state to requesting the flash at its timestamp resolution. The polling interval describes cadence and leaves the time from input arrival to the triggering poll unresolved. Subtracting host-reported processing per trial leaves a 48.27 ms median across input transport, host input handling and capture wait, and video transit to the first packet. Both that interval and the handheld input dispatch wait contribute to the slowest trials. The earlier camera runs measured a mechanical-click-to-light interval in separate sessions. A joint measurement would be needed to quantify the contribution after SDL present return.

The raw inputs are `build/phase4/cedar-latency-trace.log` and `diagnostics/moonlight-trace-events.json`. Per-trial results are in `build/phase4/cedar-latency-trace.csv`. Sub-intervals in the table overlap their containing intervals. All medians and percentiles are computed from per-trial values.

#### Input dispatch and host capture follow-up

The follow-up keeps queued Cedar, planar upload, and VSync off. On the handheld, the extended trace pairs each previously measured kernel timestamp with the SDL event-watch timestamp using joystick instance, button, and SDL event ticks. The trace separately records main-thread intervals in SDL wait, upload, render copy, and present. Their overlap with a tap's kernel-to-dispatch interval shows what the main thread was doing during the delay. An overlap identifies an active call, and the SDL wait can include event pumping as well as sleeping. The timestamps are buffered until shutdown so span logging stays outside the measured event loop.

On December 3, 2026, an unattended RG34XX-SP probe used the installed SDL 2.28.5 runtime to press a button on an in-process virtual controller. The watcher and dispatcher reported matching joystick instance, button, and event ticks. Both requested loop spans were recorded with zero buffer losses. An analyzer replay verified that it clips loop spans to the input interval and preserves the earlier trace format.

The Windows Codex chat inspected the previous 30-trial session's host logs at 13:22:44–13:25:07 UTC−5. Two fullscreen helper windows retrieved and published 60.00 and 67.16 FPS, respectively, with zero drained or activity-limited frames. Those counters are interval aggregates, and the logs had no trial-to-capture timestamps.

The Windows x64 observer built with Visual Studio and the installed Windows SDK. Its offline checks verified WGC support, trial marker recognition, XInput A/B edge handling, and the matched CSV format. An unattended one-second input-only check polled 98 times with no connected controller. A missing-display test rejected the target before capture. [Observer and analysis setup](BUILD.md#windows-capture-observer)

The first coordinated 150-second run kept the same Cedar build and stream settings as the corrected software trace. The Windows fixture retained its previous counter, so trials 31–56 belong to this session. All 26 new trial IDs matched the handheld log. Five complete scored video windows had 58.99–59.73 incoming FPS. The full session logged zero sequence gaps, video queue overflows, or render errors. All 26 controller presses matched an SDL event-watch record. The client recorded 32,624 loop spans with zero trace buffer losses.

| Handheld interval | Median | p95 |
| --- | ---: | ---: |
| Kernel input to SDL dispatch | 10.49 ms | 45.01 ms |
| Kernel input to SDL event watch | 5.68 ms | 27.88 ms |
| SDL event watch to dispatch | 0.04 ms | 17.27 ms |
| Input-dispatch wait overlapping SDL present | 9.59 ms | 36.46 ms |
| Input admission to first video packet | 39.88 ms | 63.19 ms |
| Kernel input to SDL present return | 76.37 ms | 110.98 ms |

Summed across all taps, 338.65 ms of 406.34 ms of kernel-to-dispatch wait overlapped SDL present calls (83.3%). Each of the five slowest dispatches crossed three present calls. After SDL observed those five button events, one additional present call occupied 12.77–15.13 ms before dispatch. These are elapsed call intervals on the main thread under the VSync-off configuration. Upstream SDL's present call includes flushing queued rendering commands and the backend present, so that time includes work beyond the buffer swap. [SDL 2.28.5 present implementation](https://github.com/libsdl-org/SDL/blob/release-2.28.5/src/render/SDL_render.c#L4229-L4250)

The raw handheld log is `build/phase4/cedar-joint-trace.log` and scored output is `build/phase4/cedar-joint-trace.csv`. The original Windows browser export was `diagnostics/moonlight-trace-events(1).json`. The derived session export `build/phase4/cedar-joint-browser-events.json` retains only trials 31–56.

The Windows observer attached to the display, but its first binary imported `XINPUTUAP.dll` and reported no controller. An independent check in the same session detected the virtual controller on slot 0 using desktop XInput 1.4. The observer stopped before flushing its buffered data and left a zero-byte CSV. Vibepollo's helper still reported 59.22–60.86 FPS retrieved and published across six steady windows. The probe was rebuilt to load desktop XInput 1.4 from Windows System32 and wait for the selected slot. It passed the import/load checks, synthetic B edge and marker checks, and input-only CSV smoke test after the stream. It now reports the first matched edge and marker so a pilot can verify capture before the full run. The host input-to-capture interval still needs a live run.

In the next pilot, the rebuilt observer detected desktop XInput slot 0 and recorded both the binding and scored B presses. It received 6,695 correctly sized WGC frames with no callback error, but the timestamp validity check discarded every frame before decoding the marker. The participant saw the fixture advance to Trial 1 and Cedar independently matched and presented Trial 1. That tap took 112.02 ms from the kernel input event to SDL present return, with 38.15 ms overlapping present calls before input dispatch. This single sample is a check of the fixture and client trace. No further taps were needed to diagnose the observer. The pilot logs are `build/phase4/cedar-joint-03-{trace.log,windows.csv}`.

Two unattended checks of the subsequent Windows build captured a temporary, non-activating window owned by the probe. Both decoded marker 53 using the production WGC reader and left foreground focus unchanged. In those checks, WGC reported raw source timestamps 14.67–15.31 ms ahead of callback QPC, exceeding the former 1 ms tolerance. The pilot CSV kept the aggregate rejection count, so the pilot's individual raw timestamps are unavailable. Marker detection now runs independently of source timestamp validity. The observer labels measurements based on callback QPC separately from measurements with a validated compositor timestamp. The active virtual display still needs a coordinated pilot.

In the next attempt, the Windows observer and the handheld both recorded two button edges, and neither found a trial marker. Windows inspected 6,756 valid-size WGC frames with no capture error. It rejected 6,755 compositor timestamps as ahead of their callbacks and ran marker recognition with callback timing. Win32 placed the focused Firefox fixture on the same 720 × 480, 240 Hz virtual display that the observer selected. Its native window bounds extended 8 pixels past the monitor on each side. The measured bounds alone leave the visible marker coordinates unresolved. This run has no scored trial to attribute to a marker decoding or capture delay. See `build/phase4/cedar-joint-04-trace.log`.

The calibrated browser fixture displays ID 0 continuously in fullscreen between scored flashes. The moving bar remains active, and the calibration marker does not create trials. An unattended H.264 check on the RG34XX-SP decoded both ID-0 frames, two scored IDs, and a corrupted marker through Cedar. The client matched only the two scored IDs. The fixture's browser-side check verified showing calibration on entry, replacing it for a trial flash, restoring it after the flash, and hiding it on exit.

The Windows observer now looks for valid ID 0 before reading scored IDs. It uses a bounded search around the expected position and locks the sampled geometry after calibration. The independent raster tests recognized nominal and shifted/scaled markers. In the owned-window WGC test, it confirmed ID 0 at `left=24 top=80 cells=12x12`, then decoded scored ID 53 using the callback timestamp. The active virtual display still has to pass this calibration before the next scored tap.

##### Matched handheld and Windows run

December 3, 2026. The 150-second handheld pass used the same RG34XX-SP firmware and pinned Cedar runtime as the preceding traces, with queued H.264 at 720 × 480, 60 FPS, 8 Mbps, planar upload, and SDL swap interval 0. The Windows observer ran in the browser's session, read logical B on XInput slot 0, and confirmed ID 0 on the 720 × 480, 240 Hz display at the nominal `left=24 top=80 cells=12x12` geometry. The fixture export recorded a Firefox fullscreen viewport of 720 × 480 at DPR 1. All 25 scored trials matched in the browser, handheld, and Windows logs. The additional press bound the controller. The handheld observer recorded 27,635 SDL-loop spans with no buffer loss. Seven complete video windows between the first and last tap showed 59.79–60.15 FPS incoming, and one showed 52.40 FPS. The session logged no sequence gaps, video queue overflows, or render errors.

| Interval | Median | p95 |
| --- | ---: | ---: |
| Handheld kernel event to SDL input dispatch | 6.72 ms | 23.74 ms |
| Dispatch wait overlapping SDL present calls | 6.62 ms | 20.02 ms |
| Handheld input admission to first video packet | 47.09 ms | 60.90 ms |
| Windows XInput observation to first WGC callback with the marker | 46.10 ms | 49.50 ms |
| Vibepollo's reported host processing | 0.80 ms | 0.90 ms |
| Handheld first packet to SDL present return | 26.20 ms | 32.31 ms |
| Cedar decode callback and copy within that interval | 5.16 ms | 6.65 ms |
| Handheld kernel event to SDL present return | 76.56 ms | 103.48 ms |

SDL present overlapped 190.62 ms of the 223.61 ms summed kernel-to-dispatch interval (85.2%). The observer ran a separate WGC capture session. Its input-to-callback interval includes Windows-side fixture and capture work and has different endpoints from Vibepollo's processing field and the handheld's admission-to-first-packet interval. Isolating transport or capture requires timestamps from the same video pipeline. Each scored frame's raw WGC compositor timestamp was 7.36–7.93 ms ahead of its callback QPC, outside the validation window. All Windows results use the callback endpoint. The XInput observation poll bracket had a 1.52 ms median and 1.78 ms p95.

The raw inputs are `build/phase4/cedar-joint-05-trace.log`, `build/phase4/cedar-joint-05-windows.csv`, and `diagnostics/moonlight-trace-events(2).json`. The joined per-trial results are in `build/phase4/cedar-joint-05-analysis.csv`. Reported p95 values use the nearest-rank method on the joined trials.

##### SSH-launched live pilot

December 3, 2026. The Mac launched the Windows observer into the interactive desktop with the on-demand task and pulled its CSV over SSH. The same handheld build and Cedar runtime ran at 720 × 480 with the 60 FPS H.264 request, planar upload, and SDL swap interval 0. Both sides matched trial 1 following the unscored binding press. The single scored tap took 19.98 ms from the handheld kernel event to input dispatch, with 17.23 ms overlapping SDL present calls, and 86.32 ms from the kernel event to SDL present return. Windows measured 30.79 ms from XInput to its WGC callback. This pilot verified the workflow using the shared trial ID. Use the preceding 25-tap run for latency distributions. The raw inputs and joined row are in `build/phase4/cedar-joint-06-{trace.log,windows.csv,analysis.csv}`.

##### Input-before-render comparison

The December 3, 2026 passes used the same comparison binary (`d43a80d5089111ad71393289c1857f7549b512ff6a973070904aec84e6a4a5dd` SHA-256) on the same RG34XX-SP and pinned Cedar runtime. Both requested 720 × 480, 60 FPS, H.264, and 8 Mbps with planar upload and SDL swap interval 0. The control ran first with `MOONLIGHT_INPUT_BEFORE_RENDER=0`, followed by the variant with `1`. All 25 scored trials per pass matched on the handheld and in the Windows observer CSV. The observer confirmed nominal calibration in the control and found the grid by bounded search in the variant. Both runs used WGC callback timestamps for the scored markers.

| Interval | Control median | Variant median | Control p95 | Variant p95 |
| --- | ---: | ---: | ---: | ---: |
| Handheld kernel event to SDL input dispatch | 15.23 ms | 3.73 ms | 43.69 ms | 14.19 ms |
| Handheld SDL event watch to input dispatch | 0.33 ms | 0.05 ms | 17.15 ms | 0.07 ms |
| Handheld input admission to SDL present return | 66.59 ms | 66.91 ms | 84.12 ms | 85.42 ms |
| Handheld kernel event to SDL present return | 85.53 ms | 71.07 ms | 115.68 ms | 93.08 ms |
| Windows XInput to WGC callback | 37.15 ms | 29.49 ms | 48.32 ms | 36.13 ms |

In 25 complete five-second windows per pass, starting about 20 seconds into each stream, median presentation was 59.58 FPS for the control and 59.54 FPS for the variant. The decoded-frame drop rate in those windows was 0.69% (52/7,502) and 0.75% (56/7,427), respectively. The variant had two windows at 53.20 FPS presented while the incoming rate was 54.00 and 53.60 FPS. Neither session recorded queue overflows, sequence gaps, or rendering errors.

The largest improvement appeared before input submission. Dispatch took longer than one 60 Hz frame for 12 control taps and zero variant taps. The Windows callback interval also shifted between passes and measures a separate capture session. The two traces provide one fixed-order A/B through SDL present return. A repeat in reverse order can check how much the improvement depends on run-to-run variation. The raw inputs and joined rows are in `build/phase4/cedar-input-before-render-{control,variant}-01-{trace.log,windows.csv,analysis.csv}`.

The December 3 reverse-order repeat used Moonlight Preview 0.0.10 (engine SHA-256 `97d1bb28357e83228260e9207fd278335e26c3fbab186692f1e69ba52bc01bba`), the same RG34XX-SP firmware and Vibepollo build, and the same 720 × 480, 60 FPS, 8 Mbps, H.264, Cedar planar, VSync-off settings. Both ran from a foreground NextUI test Pak with traces written to handheld temporary storage. The enabled pass (`variant-04`) ran first, followed by regular scheduling (`control-02`).

| First 25 scored taps per pass | Regular scheduling | Input before render |
| --- | ---: | ---: |
| Kernel event to dispatch, median | 28.69 ms | 8.56 ms |
| Kernel event to dispatch, p95 | 47.17 ms | 15.94 ms |
| Dispatch longer than one 60 Hz frame | 21/25 | 0/25 |
| Presentation median during scored taps | 59.58 FPS | 59.55 FPS |
| Decoded-frame drop rate during scored taps | 13/1,501 (0.87%) | 17/2,101 (0.81%) |

Pacing uses the complete five-second windows between the first and last scored taps, five for regular scheduling and seven for input-before-render. The Windows observer matched the first 25 markers in each pass. The handheld’s fixed sampling grid missed the shifted markers in the enabled pass, so its first 25 scored input records were identified by the tap sequence and relative spacing. Both series included the single unscored binding press. The largest relative timing differences between handheld and Windows tap sequences were 44.78 ms for the control and 22.22 ms for the variant. The control’s decoded markers independently matched all 26 scored taps. A paired comparison through SDL present return is available for the earlier fixed-order run. The reverse-order repeat verifies the dispatch gain and observed pacing with the variant tested first. Raw traces and Windows captures are under ignored `build/phase4/`.

##### Current Preview engine input baseline

On December 4, 2026, the RG34XX-SP ran the same engine binary as Moonlight Preview 0.0.18 (SHA-256 `950f3da5c9b45f1bd66ae13dceadbcb216b5c66be74c8001510bac20a59e860d`) with NextUI `NextUI-20261013-0` (`39a06de`), Linux 4.9.170, and the installed SDL 2.28.5. The USB-staged Desktop pass requested 720 × 480 at 60 FPS and 8 Mbps H.264 with queued Cedar planar, VSync off, and **Input before render** on. The 120-second trace excluded the first binding press. All 50 scored A-button taps matched their video markers. There were no lost SDL watch or loop-span records.

| Interval | Median | p95 |
| --- | ---: | ---: |
| Linux button event to successful Moonlight input submission | 6.277 ms | 15.737 ms |
| Linux button event to SDL event watch | 6.14 ms | 15.63 ms |
| SDL event watch to input dispatch | 0.06 ms | 0.10 ms |
| Linux button event to matching SDL present return | 77.29 ms | 98.00 ms |

19 of 50 presses reached Moonlight's input queue within 5 ms. SDL present calls overlapped 313.13 of 343.83 ms (91.1%) of total kernel-to-dispatch wait across the scored taps. After the first 15 seconds, complete five-second windows received 59.93–60.15 FPS and presented 59.35–60.18 FPS. Across the session, the handheld recorded 30 decoded-frame drops with zero sequence gaps, queue overflows, or render errors. This software baseline measures the current SDL path through present return. The raw trace, input report, and matched video rows are under ignored `build/phase4/input-target-check/control.6rMYwF/`.

##### Dedicated controller reader comparison

On December 4, 2026, the same RG34XX-SP, NextUI `NextUI-20261013-0` (`39a06de`), Linux 4.9.170, and installed SDL 2.28.5 ran the Moonlight Preview 0.0.19 engine (SHA-256 `b9d3e97303ea34a3fab05d04a8f8d3ac56cba714411433178ba0f21377906d20`). The dedicated reader ran in a USB-staged Desktop session with the same 120-second request, 720 × 480 at 60 FPS and 8 Mbps H.264, queued Cedar planar, VSync off, and **Input before render** on. The startup log confirmed the evdev reader, and all 50 scored A-button presses matched their video response after the initial binding press. The reader's event timestamp and the successful Moonlight submission timestamp use the same monotonic clock.

| Metric | Preview 0.0.18 SDL baseline | Preview 0.0.19 dedicated reader |
| --- | ---: | ---: |
| Linux button event to input submission, median / p95 | 6.277 / 15.737 ms | 0.148 / 0.545 ms |
| Taps within 5 ms | 19/50 | 50/50 |
| Linux button event to matching SDL present return, median / p95 | 77.29 / 98.00 ms | 63.53 / 74.34 ms |
| Presented FPS, median of complete windows during scored taps | 59.76 | 59.87 |

The slowest dedicated-reader sample was 0.925 ms. Median incoming FPS was 59.98 for the nine complete five-second control windows and 59.96 for the ten dedicated-reader windows during the scored taps. There were 11 and 6 decoded-frame drops in those windows, respectively. The dedicated session reported zero sequence gaps, queue overflows, and render errors. The input comparison covers the handheld path into Moonlight's queue. The present-return numbers include host and video stages that varied between sessions, and the test has no LCD timing. The raw trace and analysis are under ignored `build/phase4/input-target-check/dedicated.NMnFVh/`.

##### December 12 Moonlight Next 0.3.5 live software trace

The RG34XX-SP ran NextUI `NextUI-20261013-0` at `39a06de` with Linux 4.9.170. A temporary USB launcher ran the installed Moonlight Next 0.3.5 engine, based on Moonlight Embedded 2.7.1 at `33142e5` (engine SHA-256 `e36e23cf6cf2aa5ecf82d4f24722bad1dca6b991425952134928d10431a96d12`). The Desktop session used the Windows controller fixture at 720 × 480, 60 FPS, and 8 Mbps H.264. The log confirmed queued low-delay Cedar with NV12 texture upload, VSync off (swap interval 0), input before render on, the dedicated evdev reader, and a 1,024-sample ALSA period at 48 kHz stereo.

All 25 scored A-button presses matched a unique presented marker. The initial binding press was excluded. The handheld trace uses monotonic event times and records the return from SDL present for the first frame showing each marker. The last timestamp precedes the LCD response. This single session measured the combined configuration.

| Interval | Mean | Median | p95 | Range |
| --- | ---: | ---: | ---: | ---: |
| Linux button event to matching SDL present return | 45.75 ms | 45.78 ms | 62.59 ms | 32.37–66.92 ms |
| Linux button event to Moonlight input submission | 0.166 ms | 0.139 ms | 0.290 ms | 0.082–0.535 ms |

The three complete five-second windows during the scored taps had a median of 60.03 incoming and 59.76 presented FPS, with three decoded-frame drops. The 120-second session had 36 decoded-frame drops, zero video sequence gaps, queue overflows, or render errors, and zero lost input or SDL trace records. The engine exited with status 0 and the host returned to idle. The local trace and scored rows are under ignored `build/phase4/live-0.3.5.XSokaG/`.

##### Sustained gameplay follow-up

On December 3, 2026, the gameplay stream lasted 8 minutes 14 seconds through the Moonlight Preview 0.0.10 native frontend on the same RG34XX-SP firmware and Vibepollo build. The tester chose Dark Souls III because they knew its timing. The stream used the saved 720 × 480, 60 FPS, 4 Mbps profile with Cedar planar, VSync off, and input-before-render enabled by the temporary test Pak. The tester reported noticeable delay in the picture and sound while playing. His estimates varied, and this session recorded frame cadence and errors while the controller was in use.

In the 74 complete five-second windows with at least 59 incoming FPS, median presentation was 59.56 FPS. Across the session, the handheld dropped 163 of 25,681 decoded frames (0.63%) with no queue overflows, packet sequence gaps, renderer errors, audio decode errors, or playback queue resets. Desktop disconnected cleanly. The Windows log recorded the WGC helper connection breaking 58 seconds into the run, the virtual display disappearing, and capture restarting after display recreation. This coincided with two handheld windows receiving zero video frames.

The regular-scheduling run used the same game and stream profile. The tester ended the run after 4 minutes 10 seconds and said the enabled run had felt better. Median presentation was also 59.56 FPS in its 37 complete windows with at least 59 incoming FPS. It dropped 83 of 12,821 decoded frames (0.65%) and reported no queue overflows, sequence gaps, renderer errors, audio decode errors, or playback queue resets. Windows again lost the virtual display and restored capture. The handheld again recorded two windows with zero incoming video. Total gameplay latency and the reason Windows drops the display remain open. Filtered device and host logs for both runs are under ignored `build/phase6/input-gameplay/`.

## Cedar abrupt process exit

On December 3, 2026, the USB-staged Moonlight TSP probe at `b36a39c` with the local lifecycle patch used the hash-verified TrimUI v1.1.1 decoder runtime from Moonlight Preview 0.0.11. The RG34XX-SP ran Base OS 1.4.0 and NextUI `NextUI-20261013-0` at `39a06de` on Linux 4.9.170. Each of three runs decoded 600 frames from the existing 720 × 480 H.264 fixture before the test sent `SIGKILL` to the scoped probe process.

The ION heap showed 15,167,488 allocated bytes with 7,770,112 orphaned bytes while the decoder was active. After each forced exit, the counters returned to 7,397,376 allocated bytes and zero orphaned bytes. Observed CMA free memory was 60,360 KiB throughout. A new process then decoded all 120 fixture frames with zero decode and frame errors and released the resources on exit. This probe covered the decoder and ION heap. The live Desktop engine test covers the frontend, SDL video and audio, and reconnection. Filtered output is in ignored `build/phase6/cedar-crash/recovery.log`.

## Live Desktop engine crash

On December 3, 2026, Moonlight Preview 0.0.11 streamed the flash-and-beep clip at 720 × 480, 60 FPS requested, 4 Mbps H.264, Cedar planar, VSync off, and regular input scheduling. The test used the same RG34XX-SP firmware and Vibepollo 2.18.9 build. After the tester confirmed picture and sound, an ADB helper verified that the installed frontend owned the sole active Desktop engine and sent `SIGKILL` to that engine.

The frontend reopened and showed the stream error. At that screen the PCM device was closed, the framebuffer mode matched, and the observed ION total and orphan count had returned to 7,397,376 and zero bytes. The paired host kept Desktop resumable. The tester reopened Desktop and confirmed normal playback and controls. The disconnect chord then cleared the host session. The final idle device snapshot matched the starting snapshot.

Immediately after the forced exit, the codec's digital gain remained at 63/63 even though the PCM device had closed. It returned to 22/63 after the clean stop. Version 0.0.12 adds a frontend-side restore for that control when the RG34XX-SP stream process exits unexpectedly, the codec remains at full digital gain, and PCM is closed. The helper leaves the normal audio cleanup path in charge during a clean exit.

The 0.0.12 live repeat used the same handset, host, clip, and stream settings. Digital gain was 22/63 before streaming and 63/63 during streaming. After the forced exit it returned to 22/63 before the frontend showed the error and before Desktop was reopened. At that point the mixer fingerprint, ION counters, CMA free memory, framebuffer mode, and closed PCM state matched their pre-stream values. After reconnection the engine decoded media and exited cleanly with zero renderer, audio decode, or audio queue errors. The paired host returned to idle, and the final resource snapshot matched the initial snapshot. Filtered snapshots and logs are under ignored `build/phase6/live-crash/`.

## Install archive streaming

On December 3, 2026, the extracted 0.0.12 H700 install archive streamed Desktop from Vibepollo 2.18.9 to the RG34XX-SP running NextUI `NextUI-20261013-0` at `39a06de`. The temporary test entry used a copy of the saved host profile and the existing pairing identity. The engine confirmed FFmpeg, regular input scheduling, VSync off, and a 720 × 480, 60 FPS, 4 Mbps H.264 request. The tester saw and heard the flash-and-beep fixture and moved the pointer with the handheld.

The 47.29-second stream received and decoded 2,667 frames at 56.39 FPS and presented 2,651 at 56.06 FPS. It dropped 16 frames with zero sequence gaps, render errors, audio decode errors, audio queue errors, or playback queue resets. The tester reported a 3 ms final network RTT from the summary. The disconnect chord ended Desktop on Windows, and the final device resource snapshot matched the initial snapshot. The archive's SHA-256 is `77d3bb86afe9aeca6a5f844639756ec737594f531a0296ba032e9bad9b76c832`. Filtered logs and snapshots are under ignored `build/phase6/package-live/`.

## SDL audio playback queue recovery

December 3, 2026. The probe used the RG34XX-SP's installed NextUI SDL 2.28.5 with ALSA, stereo S16 at 48 kHz, and a 4,096-sample period. It submitted 120 paced 10 ms Opus silence packets through the Moonlight playback callback, let the queue drain, then paused the SDL device and submitted 120 packets in a burst. It resumed playback and measured the pending SDL queue after 400 ms. The old and updated builds negotiated the same period and both reached a steady playback peak of 17,280 bytes (90 ms). The updated build recorded zero queue resets during the paced section.

| SDL pending audio | Original | With the two-period limit |
| --- | ---: | ---: |
| Peak during the burst | 230,400 bytes (1,200 ms) | 32,640 bytes (170 ms) |
| Immediately after the burst | 230,400 bytes (1,200 ms) | 1,920 bytes (10 ms) |
| 400 ms after playback resumed | 164,864 bytes (859 ms) | 0 bytes |

On overflow, the client discards the pending SDL playback queue and enqueues the newly decoded block. During the synthetic burst the guard reset the queue seven times. SDL's queued byte count covers software pending playback. The probe log is in `build/phase6/audio-check/device.log`. [SDL audio queue measurement](https://wiki.libsdl.org/SDL2/SDL_GetQueuedAudioSize) · [SDL queue clearing](https://wiki.libsdl.org/SDL2/SDL_ClearQueuedAudio)

In the December 3 live check with Moonlight Preview 0.0.9, the tester played the synchronized flash-and-tone clip, walked into the weak Wi-Fi spot, and returned to good coverage. He reported that the picture and sound cut out and resumed in sync, avoiding the earlier observed 4–5 second wait for audio after returning. The log showed one 278.67-second Desktop stream at 720 × 480, 60 FPS requested, and 4 Mbps, with 511 video sequence gaps, four audio concealment blocks, and 31 SDL queue resets across the session. The pending software queue peaked at 32,640 bytes (170 ms). The stream later ended cleanly and Vibepollo acknowledged the disconnect. The sync judgment was subjective and the reset count covers the full run. Relevant lines are in `build/phase6/av-sync/live-recovery-01.log`.

### Comparing playback periods on the RG34XX-SP

On December 8, 2026, an offline USB fixture exercised the SDL audio path on the RG34XX-SP with NextUI `39a06de` and the pinned Moonlight Embedded `33142e5` engine. Each pass submitted 600 paced 10 ms Opus silence packets at 48 kHz stereo. Both used the same 32,768-byte SDL queue limit. ALSA reported the requested period and a two-period buffer in both passes.

| Negotiated period | ALSA buffer capacity | SDL queue p50 after enqueue | SDL queue p95 after enqueue |
| --- | --- | --- | --- |
| 4,096 samples | 8,192 samples | 52 ms | 91 ms |
| 1,024 samples | 2,048 samples | 21 ms | 30 ms |

Both passes decoded all 600 blocks with zero SDL queue errors or resets. The ALSA status snapshots all reported `RUNNING`. The SDL queue estimates use the pending bytes sampled just before enqueue plus the submitted block. Acoustic delay, audible underruns, and stability during a live stream still need testing. The log is under ignored `build/controller-probe/audio-bench.iRph0n`.

### Live playback period comparison

The tester tested both periods by listening on the RG34XX-SP. He reported essentially no perceptible audio lag at 1,024 samples, little audible quality difference, and occasional garbles that seemed roughly as frequent with both periods. The engine logs confirmed that both completed sessions used 720 × 480, 60 FPS requested, 8 Mbps, queued Cedar, and 48 kHz stereo through SDL/ALSA.

| Negotiated period | Session duration | SDL queue p50 | SDL queue p95 | Logged ALSA underruns |
| --- | --- | --- | --- | --- |
| 4,096 samples | 65.499 s | 52 ms | 91 ms | 0 |
| 1,024 samples | 362.099 s | 38 ms | 57 ms | 1 |

Both sessions logged zero concealed blocks, decode errors, SDL queue errors, and queue resets. Both ended cleanly. The queue figures describe client software buffering. The tester’s listening comparison describes the perceived result. The sessions had different durations, so they leave the relative underrun rate unmeasured. The filtered log is under ignored `build/controller-probe/audio-live-summary.CGCCDe`.

## RG34XX-SP lid close and wake

On December 3, 2026, Moonlight Preview 0.0.10 ran on NextUI `NextUI-20261013-0` (`39a06de`), Linux 4.9.170, with Moonlight Embedded `33142e5` plus the local patches and Vibepollo 2.18.9 (`c286d08`). The Desktop test used 720 × 480 at 60 FPS, 4 Mbps H.264, Cedar planar, VSync off, and regular input scheduling. The tester closed the lid with USB unplugged and reported the Windows app list after wake. The handheld log recorded lid detection, transport disconnection and host Desktop termination before the NextUI helper ran. The kernel recorded suspend entry and exit, and the helper returned successfully. The paired host reported `SUNSHINE_SERVER_FREE` and `currentgame=0` before the next Desktop launch.

The tester confirmed picture, sound, and controls after reconnecting. The fresh session logged zero renderer, audio decode, or audio queue errors, then ended cleanly with the disconnect chord. USB ADB required a restart after resume on this unit. Filtered evidence is under the ignored `build/phase6/lid-check/` directory.

On December 5, 2026, Moonlight Next `784b221` on the same RG34XX-SP and NextUI `39a06de` was tested with Steam Big Picture. **Terminate on pause** was enabled for that app in Vibepollo. With USB ADB attached, the engine logged the lid close and exited with status 21. The kernel log recorded a suspend entry and exit 11.64 seconds apart, and the NextUI helper returned successfully. The tester saw the retry screen on wake, then Apps reopened automatically. He selected Big Picture again and confirmed the stream worked. The logs record frontend restart and a fresh engine connection after selection. Raw capture is under ignored `build/host-shutdown/capture-folcrpnl/`.

## Wi-Fi dropout and app-list recovery

On December 5, 2026, Moonlight Next `35bfadd` ran on an RG34XX-SP with NextUI `39a06de` and Vibepollo 2.18.9 (`c286d08`). The established Steam Big Picture session requested 720 × 480 at 60 FPS and 12 Mbps. The handheld left Wi-Fi coverage with USB unplugged. The saved engine log reported an ENet error, exited with status 23, and showed the frontend reopen. Vibepollo logged a ping timeout, closed Big Picture with **Terminate on pause**, and dispatched display restoration. The tester saw the recovery screen after returning to coverage.

After USB ADB was restored, the handheld could ping the PC and the Mac could reach Vibepollo's web UI and plain GameStream endpoint. The paired app-list check on the handheld timed out with zero apps. The Mac established TCP to the paired GameStream port in about 25 ms, then timed out during TLS. The tester reopened Moonlight and selected the saved PC after restarting ADB. With that recovery screen waiting, Vibepollo was restarted. The tester saw Apps open without further input, and a fresh paired check retrieved four apps. Raw captures are under ignored `build/host-shutdown/capture-3gwisx2e/` and `build/host-shutdown/capture-t5lz42di/`.

## First Desktop stream on the RG34XX-SP

December 2, 2026, over the handheld's Wi-Fi. Moonlight Embedded 2.7.1 used FFmpeg 6.1.6 H.264 software decoding and NextUI's Mali/OpenGL ES 2 SDL renderer. The client requested 720 × 480, 60 FPS, and 8 Mbps. The decoded frames were 720 × 480, 8-bit 4:2:0. The Windows virtual-display mode still needs verification.

| Measurement | Result |
| --- | --- |
| Session length | 30.000 s in the SDL event loop |
| Decoded frames | 585 |
| Submitted for presentation | 573, or 19.10 FPS |
| Discarded before presentation | 12 |
| SDL upload/copy errors | 0 |
| Estimated control-channel RTT at exit | 1 ms, estimated variance 1 ms |
| Process CPU | 14.07% of aggregate CPU time in one two-second sample |
| Resident memory | 48,424 KiB in the same sample |
| Audio | ALSA internal codec, S16_LE, 2 channels, 48 kHz |
| Audio period and buffer | 4,096 and 8,192 samples, about 85 and 171 ms respectively |

The client exited 0, the control peer acknowledged disconnection, and the ALSA playback device closed. The 19.10 FPS figure counts calls to SDL presentation and includes stream startup. A repeat with continuous 60 FPS source motion and an incoming-frame count is needed to locate the throughput limit. Physical scanout, auditory confirmation, and controller response require separate observations. The local raw stream log is `diagnostics/phase2-desktop-clean.txt`.

## Continuous-motion procedure

Run `make benchmark-fixture` to generate a 90-second 720 × 480 H.264 clip at 60 FPS. It also contains a short stereo tone every two seconds. FFprobe verifies the video dimensions, frame rate, frame count, and audio format. Save its SHA-256 with each benchmark.

Play the clip fullscreen on the Windows display Vibepollo captures. Run `./scripts/baseline-device.sh stream HOST Desktop` from the Mac. The client requests 720 × 480, 60 FPS, H.264 at 8 Mbps, and stereo for 30 seconds. Confirm the motion and tones on the handheld and use a controller-aware screen to verify host response separately.

The client reports five-second windows and a session total. Incoming frames are complete video units that reach the decode callback after depacketization. Sequence gaps can reflect packet loss or frames discarded before decode. Presented FPS counts submissions to SDL, and controller-event counts record accepted sends from the client. These counters do not measure physical scanout or the host's response to controller input.

### Continuous-motion run

December 2, 2026. Test clip SHA-256 `5858aba9b736847d76127a46f8ffe1a843bb9aba3e619dcf67f0cdf2ac222aad`. The Windows browser opened the generated clip. The tester moved its window onto the captured display and saw the motion on the handheld. The client requested the same H.264, 720 × 480, 60 FPS, and 8 Mbps settings as the first Desktop run.

| Measurement | Result |
| --- | --- |
| Measured session | 30.003 seconds |
| Incoming, decoded, and submitted to SDL | 954 frames at each stage, 31.80 FPS across the session |
| Five-second incoming windows after startup | 33.00–33.80 FPS |
| Sequence gaps, queue drops, render errors | 0 at each counter |
| CPU | 27.74–28.97% of aggregate CPU time across five three-second samples with active playback; the sixth overlapped shutdown |
| Estimated control-channel RTT at exit | 2 ms, estimated variance 1 ms |
| Audio | ALSA stream opened at 48 kHz stereo. The PCM closed at disconnect. |
| Controller | Zero button and axis events accepted in this run. |
| Disconnect | Control peer acknowledged the disconnect and the client exited 0. |

The low rate is visible at the point video reaches the client decoder. SDL kept up with the frames delivered. The baseline uses direct submission, which runs decoding on the video receive thread. Host capture cadence and receive-thread backpressure are still possible explanations. The fixture frame rate alone cannot establish the Windows capture display mode.

Logs are `diagnostics/phase2-motion-stream.txt`, `diagnostics/phase2-motion-resources.txt`, and `diagnostics/phase2-motion-fixture.txt`.

The tester did not hear the original clip's tones. FFmpeg measured a peak of −32.3 dBFS. The internal ALSA speaker switch was on, and the tester heard a three-tone WAV played locally through ALSA. The louder follow-up clip keeps the same H.264 video and uses 660 Hz bursts with a measured peak of −14.8 dBFS.

The louder follow-up recorded 5,929 decoded Opus blocks and zero decode or SDL queue errors. The peak across the entire session reached full scale. That peak establishes a signal in the client PCM but does not identify the test tones. The tester confirmed that music played on Windows came through the handheld. The client presented 948 of 949 decoded video frames over 30.000 seconds. It again recorded zero controller events. See `diagnostics/phase2-audio-stream.txt`.

### Direct versus queued decode

The foreground bench logs completed video reassembly before the decoder queue, queue overflow, decoder input/output, and SDL submissions. Decode callback duration includes packet copying, FFmpeg work, and frame handoff. The p95 histogram reports the lower bound of a one-millisecond bucket. Read the Windows capture mode and verify gamepad response while the stream is active.

Windows reported **720 × 480 at 240 Hz** for both desktop mode and active signal on Display 2, attached to the Sunshine Virtual Display Driver. The first foreground two-pass run logged 19.26 FPS direct and 19.43 FPS queued, with no queue overflows, frame sequence gaps, or SDL render errors. Its decoder callback p95 bucket was 4 ms for both modes. The playback content differed from the controlled motion test, so use the matched motion run for the throughput comparison.

Windows enumerated the controller as **Virtual HID Framework**. During the queued pass, the handheld kernel reported a B press and release, and the client logged two successful controller sends. A subsequent run sent 36 button events in the queued pass, and the tester confirmed the physical handheld inputs registered in Windows `joy.cpl`.

### Windows browser playback versus streaming

The benchmark page used [video frame callbacks](https://wicg.github.io/video-rvfc/) to count frames submitted for Windows browser composition. The tester confirmed the fullscreen clip was visible on the handheld. With the page fullscreen on the 720 × 480 virtual display, three consecutive two-second playback samples measured 58.97, 60.53, and 59.97 FPS with zero browser-reported drops. In the overlapping final queued windows, the handheld reassembled 32.80 and 33.55 FPS before FFmpeg. FFmpeg and SDL kept pace with those incoming frames. The queued pass had zero queue overflows and sequence gaps across the whole session. The foreground pair started before the motion clip played, so its full-session rates are not matched continuous-motion rates.

This places the observed throughput shortfall between Windows browser composition and completed frames at the handheld. The host-side session history below traces the reduced cadence to the Windows sender. On the handheld, the queued decoder callback averaged 3.51 ms, with a p95 in the 5–6 ms bucket and an 8.53 ms maximum in this pass.

Evidence: `diagnostics/phase2-windows-display.png`, `diagnostics/phase2-matched-motion.txt`, `diagnostics/phase2-host-playback.jsonl`.

### Vibepollo host counters

Vibepollo 2.18.9 used Windows Graphics Capture (WGC) with direct shared-frame input to NVIDIA NVENC H.264. The benchmark session log recorded 240 Hz display stamping, an encoding threshold of 16.67 ms, and the requested 8 Mbps. An RTSS limiter attempt failed and the NVIDIA Control Panel limiter then applied 60 FPS.

| Run or slice | Vibepollo frames sent | Host processing sample | GPU encoder utilization |
| --- | --- | --- | --- |
| Original motion run after startup | 32.5–35.0 FPS, median 33.5 | 0.8–1.0 ms | 1.1–1.3% |
| Matched browser motion on the virtual display | 32–33 FPS in the overlapping host samples | 0.8–1.0 ms | 1.2–1.3% |

Vibepollo reported zero video drops and zero client-reported losses in these samples. Its session-history FPS comes from changes in the host's frames-sent counter. The UI's encode-latency field samples the most recent frame's host processing latency at packetization. The sender is already below 60 FPS and shows no sign of encoder saturation in these samples. WGC capture cadence and host frame pacing are the remaining candidates. The info-level host log identified the backend and encoder but did not provide a per-frame capture trace. [FPS sampler](https://github.com/Nonary/Vibepollo/blob/c286d08628ea059d013e94c65869e4260576d2d0/src/session_history_sampler.cpp), [Host processing counter](https://github.com/Nonary/Vibepollo/blob/c286d08628ea059d013e94c65869e4260576d2d0/src/stream.cpp)

Filtered counters are stored in `diagnostics/phase2-vibepollo-host-counters.json` and `diagnostics/phase2-vibepollo-motion-counters.json`.

### Windows capture-helper counters

On December 3, 2026, a read-only review of the Windows helper logs recovered capture and publication counters for the December 2 sessions. For the original RG34XX-SP motion run above, the helper window ending at 23:13:49.576 UTC−5 lasted 15.137 s and counted 525 retrieved frames (34.684 FPS), 416 publications to the host (27.483 FPS), 109 frames rejected by activity admission, and zero additional frames drained from the pool. This establishes a lower rate before host pacing in that window. The helper adopted a 240 FPS admission target in the final second of the sample, so the window covers two activity states.

The matched 59–60 FPS browser playback at 23:34:25–29 UTC−5 began after the helper's final sample ended at 23:34:18.717. The helper's Info-level diagnostics report interval aggregates. [Vibepollo 2.18.9 helper source](https://github.com/Nonary/Vibepollo/blob/c286d08628ea059d013e94c65869e4260576d2d0/tools/sunshine_wgc_capture.cpp#L1461-L1540)

### December 3 capture-to-handheld repeat

The RG34XX-SP ran NextUI `NextUI-20261013-0` at `39a06de`, Base OS 1.4.0, and the Moonlight Embedded 2.7.1 benchmark Pak. The two 42-second passes used the same fixture SHA-256 recorded above and requested 720 × 480, 60 FPS, H.264, and 8 Mbps. Vibepollo 2.18.9 used WGC direct shared-frame input and NVENC on the 240 Hz virtual display, with the NVIDIA limiter at 60 FPS.

The Mac browser meter received 40 visible 720 × 480 samples at 09:18:50–09:20:08 UTC−5, with a median of 60.47 FPS and zero browser drops. The browser reported windowed playback during that sustained interval. The host independently classified the steady periods as `fullscreen-visible`. Each table row gives the steady 15-second helper sample, overlapping dashboard send samples, and the range of full five-second windows after the handheld rate settled in that pass.

| Handheld decode submission | Helper sample, UTC−5 | WGC retrieved / published FPS | Host sent FPS | Handheld incoming FPS | Handheld submitted to SDL FPS |
| --- | --- | --- | --- | --- | --- |
| Direct | 09:18:54.777–09:19:09.922 | 60.15 / 60.15 | 60 | 59.95–60.15 | 59.18–59.59 |
| Queued | 09:19:39.689–09:19:54.822 | 60.00 / 60.00 | 60 | 59.95–60.16 | 59.55–59.59 |

Both steady helper samples had zero extra drained frames, activity-admission rejections, and helper drops. Both handheld passes had zero sequence gaps, queue overflows, and render errors. The repeat establishes 60 FPS throughput under the observed playback conditions. It leaves the earlier ~33 FPS unexplained. The handheld booted at 07:45 UTC−5 and the running Vibepollo installation has a startup log from 00:01 UTC−5 on December 3. Both events occurred between the low-rate test and this repeat, so the measurements cannot isolate the handheld restart as the cause.

## Cedar hardware decode

December 3, 2026. Device RG34XX-SP, Base OS 1.4.0, NextUI `NextUI-20261013-0` at `39a06de`, Linux 4.9.170 AArch64. The headless run used an adapted Moonlight TSP probe at `b36a39c18cc36347e417c5df3f04875f4d9652c8` and the SHA-256-verified Cedar runtime from TrimUI Smart Pro firmware v1.1.1. It used the first 120 frames of the motion fixture as Annex B H.264 High Profile at 720 × 480, 60 FPS, 8-bit 4:2:0, with zero B-frames. The resulting stream SHA-256 was `e5a1df0201055cac6dfe64a2b43dc0da9c07803c6cf393f9a247a6821d628a23`.

`make cedar-test` returned all 120 pictures, including the last picture at end of stream. It verified all 62,208,000 visible NV12 bytes against macOS FFmpeg 8.1.2. Both outputs had SHA-256 `dc8a6f235a4aba3d1ef34f53928f1aa5a748e4aab46d1485c7460d0c78849027`. The decoder returned no frame errors or frame-buffer shortages. Three separately launched Cedar runs ended with unchanged `CmaFree` (60,360 KiB), active ION heap allocation (7,397,376 bytes), and zero orphaned bytes. The vendor libraries emitted `CdcIonFree` `EINVAL` warnings during the test. The counters cover process exit and leave cleanup within a long-running process unverified.

The decode-only timing comparison alternated three independent runs per decoder, pacing the same access units at 60 FPS without dumping pixels. The FFmpeg 6.1.6 test used the Phase 2 libraries, four slice threads, and the low-delay flag. Cedar appended the fixture PPS and waited for the parser, with three display-hold buffers and zero smooth buffers. Both measurements use monotonic timestamps from input submission to availability of the picture with the corresponding PTS. CPU is process time divided by wall time.

| Decoder | p50 across runs | p95 across runs | CPU, one core | Pictures before drain |
| --- | --- | --- | --- | --- |
| FFmpeg 6.1.6 software | 9.76–9.83 ms | 10.15–10.32 ms | 58.0–58.4% | 120 / 120 |
| Cedar H.264 with PPS and parser wait | 18.55–18.59 ms | 18.72–18.78 ms | 4.0% | 119 / 120 |

Cedar's decode call itself took about 1.6 ms at p50. A picture typically became available one submission later, and the final picture appeared during drain. Changing the display-hold count from three to one preserved the one-frame delay. These measurements cover decoded picture availability. Live stream, rendering, and input-to-photon latency remain separate benchmarks.

### Cedar low-delay output and live streaming

December 3, 2026. The handheld firmware, pinned decoder runtime, fixture, and measurement method matched the decode-only test above. With PPS and parser wait enabled in both passes, enabling Cedar's `IS_MIRACAST_STREAM` output flag changed p50 picture availability from 18.64 ms to 1.86 ms and p95 from 18.78 ms to 1.98 ms. The flagged test used 3.5% of one core with pixel dumping disabled. The headless verification then returned all 120 pictures before drain. All NV12 bytes matched the software reference.

The live client used the queued Cedar backend and the existing Mali SDL GLES2 renderer. A 95-second 720 × 480 H.264 session at 8 Mbps received and decoded all 5,575 frames. It presented 5,543 frames with zero sequence gaps, queue overflows, or render errors. Fullscreen playback on the virtual display had a 60.47 FPS median and zero browser drops. Once the scene was moving, the handheld's incoming five-second windows were about 60 FPS. The Cedar decode callback includes the compressed copy, parser wait, decode, conversion to the SDL upload format, and queue handoff. Its mean was 5.86 ms and its p95 fell in the 8 ms bucket.

An immediately following 75-second FFmpeg run used queued delivery and the same fixture, request, display size, and SDL renderer. Browser playback was windowed on the virtual display, with a median of 60.00 FPS after moving the window. It also sustained about 60 FPS incoming after startup. The FFmpeg callback averaged 8.64 ms and its p95 fell in the 12 ms bucket. For steady motion, process CPU sampled every three seconds from `/proc` averaged one-core equivalents by interval. The median was 72% of one core for Cedar (26 samples) and 136% for FFmpeg (20 samples). The playback modes differed and the measurements were taken at the process level, with screen, radio, and total-device power outside the measurement.

An isolated test binary injected a Cedar submission failure after five pictures. The client switched to FFmpeg, requested an IDR, and resumed SDL presentation during the same session. The 10-second test accepted 264 incoming frames, decoded and presented 262, and logged one sequence gap and zero render errors. The injected failure was confined to the test binary.

### Cedar buffer lifecycle soak

December 3, 2026. The RG34XX-SP ran Base OS 1.4.0, NextUI `NextUI-20261013-0` at `39a06de`, and Linux 4.9.170 AArch64. `make cedar-soak` used the same pinned TrimUI runtime, patched Moonlight TSP probe, and 120-frame H.264 fixture as the earlier Cedar tests. Both passes looped the fixture at 60 FPS with the low-delay flag, PPS suffix, and parser wait enabled. The probe checked picture PTS order and returned each picture before continuing.

| Test | Pictures returned | Elapsed | p95 picture availability | Frame errors |
| --- | --- | --- | --- | --- |
| 20 decoder open/close cycles in one process | 2,400 / 2,400 | 40.19 s | 2.03 ms | 0 |
| Continuous playback with one decoder | 5,400 / 5,400 | 89.99 s | 2.03 ms | 0 |

Every close returned to three descriptors, one thread, 7,397,376 bytes of active ION allocation, and zero orphaned ION bytes. Free CMA stayed at 60,340 KiB. During continuous playback the ION heap stayed at 15,167,488 bytes, including 7,770,112 bytes the kernel listed as orphaned, and returned to baseline on close. Process RSS leveled off after warming up. The test covered headless Cedar buffer ownership with a repeated two-second stream. Logs are in ignored `build/phase3/soak.*`.
