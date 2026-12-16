# Build and deployment

## macOS prerequisites

| Tool | Status on the development Mac |
| --- | --- |
| Host | Apple Silicon (`arm64`), Xcode active, Apple clang 21.0.0. |
| Build tools | Git 2.54.0, Make 3.81, CMake 4.3.4, pkg-config, Python 3, and Homebrew available. |
| Docker | Server reachable, version 29.10.1, architecture `aarch64`. |
| ADB | Version 37.0.1 at `~/Library/Android/sdk/platform-tools/adb`. USB shell verified. |
| ELF inspection | Xcode `xcrun llvm-objdump` available. A standalone Linux cross-compiler and `readelf` were absent from PATH. Use the H700 container toolchain and its ELF tooling for the Linux build. |
| Native macOS UI preview | SDL2 is available through pkg-config. SDL2_ttf and SDL2_image are missing. These are needed when the UI preview starts. |
| Video fixtures | FFmpeg is available on the Mac. |

## Hardware probe

```sh
make probe
mkdir -p diagnostics
make probe > diagnostics/device.txt
```

By default the script expects one USB ADB device and can find the standard macOS Android SDK installation. Set `ADB` to a different executable or `ADB_SERIAL` to a specific device. The report is written to standard output and the local `diagnostics/` directory is ignored by Git. The handheld's legacy ADB daemon supports PTY shell commands.

## Phase 1 workflow

Start Docker Desktop and connect the handheld over USB. Run these targets from the project directory.

| Command | Result |
| --- | --- |
| `make doctor` | Checks Docker, ADB, the NextUI H700 layout, and the handheld's kernel and libc. |
| `make build` | Builds `build/h700/moonlight-smoke` with the pinned ARM64 toolchain. |
| `make inspect` | Prints the compiler version, binary SHA-256, ELF headers, dependencies, and required symbol versions from the last successful build. |
| `make smoke` | Builds, uploads the binary to a private directory under `/tmp`, checks its SHA-256, runs it, and removes the temporary files. |
| `make deploy` | Builds and stages the Pak on the handheld's SD filesystem, verifies the executable, and installs it as `/mnt/SDCARD/Tools/h700/Moonlight.pak`. Repeat deployments refresh the executable when the existing Pak is from this Phase 1 workflow and its launcher and metadata match. |
| `make logs` | Reads the log from the latest launch of **Tools → Moonlight**. |

The ADB commands accept the same `ADB` and `ADB_SERIAL` overrides as `make probe`. The Base OS ADB shell uses a PTY, so the commands explicitly retrieve the remote status.

When opened from the handheld, the Pak logs the NextUI environment fields the project needs, checks that its own userdata directory is writable, runs the smoke executable, and returns its status to NextUI. Its log is `$LOGS_PATH/moonlight-phase1.txt`.

## Verified build and USB execution

The build pins `ghcr.io/loveretro/h700-toolchain@sha256:9813792fa888861fb3f9c6fede8cf192ea276e8091d6cd9541033ba09627bb26`. The official image provides the `aarch64-nextui-linux-gnu-gcc` 8.3.0 cross-compiler and a TrimUI-derived sysroot. The build passes the source over standard input and returns the output archive, which avoids Docker Desktop file sharing for the local project directory. [NextUI build documentation](https://nextui.loveretro.games/development/build/), [Pinned toolchain Dockerfile](https://github.com/LoveRetro/h700-toolchain/blob/04faa348c112617fc6b99be62308099ee6d43581/Dockerfile)

The smoke executable is a dynamically linked, little-endian AArch64 ELF with interpreter `/lib/ld-linux-aarch64.so.1`, a single `libc.so.6` dependency, and a `GLIBC_2.17` symbol requirement. Two builds produced the same SHA-256. USB ADB verified the uploaded bytes and ran the executable on Linux 4.9.170 with glibc 2.35. It printed `moonlight-smoke: ok` and returned 0. The sysroot embeds a GNU/Linux 4.19 ABI note in the binary. Future code that exercises kernel interfaces needs its own on-device test against 4.9.170.

The verified Pak install path is `/mnt/SDCARD/Tools/h700/Moonlight.pak`. It contains the smoke binary, `launch.sh`, and minimal local metadata. The tested deployment writes only the staged Pak and the verified install location. [NextUI Pak conventions](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/PAKS.md)

The installed launcher also ran over ADB with the expected H700 path values and a temporary log directory. It verified that the Moonlight userdata directory was writable and returned 0. Opening Tools → Moonlight then verified the same path and exit status with the environment supplied by NextUI. The launcher log shows NextUI started again immediately.

## Phase 2 development runtime

```sh
make baseline
make baseline-check
./scripts/baseline-device.sh list
./scripts/baseline-device.sh pair HOST PIN
./scripts/baseline-device.sh stream HOST "APP NAME"
```

The runtime uses the pinned ARM64 Ubuntu 22.04 base image, the upstream client and submodule revisions, and the SHA-256-verified FFmpeg H.264 build. Ubuntu package versions are recorded in `build/baseline/build-packages.txt` for each build. The runtime export checks AArch64 ELF headers and a glibc version ceiling of 2.35. Platform libraries such as SDL2 and ALSA resolve from the handheld. The running client and its private library dependencies live in a temporary directory. Pairing keys live under `/mnt/SDCARD/.userdata/h700/Moonlight/keys`, outside the Pak.

The first live test uses 720 × 480 at 60 FPS, 8 Mbps, H.264 and stereo. The client uses the stock Moonlight app list and pairs by PIN over the local network. The streaming event loop runs for 30 seconds and exits through the normal disconnect path. The embedded quit combination is **Start + Select + L1 + R1** with a recognized controller mapping.

### Verified on the handheld

Moonlight Embedded 2.7.1 started on the device. SDL reported its `mali` driver, a 720 × 480 mode, and one mapped `ANBERNIC-keys` controller. The handheld found the Windows host over mDNS, paired by PIN, and fetched the app list. Direct host entry is also supported. Start permission is controlled per client in the Vibepollo Web UI under **Client Management**.

The firmware runs Avahi without its D-Bus service. The development client uses direct IPv4 mDNS lookup for the GameStream service. The handheld verified discovery and app listing without an explicit host argument.

### Foreground capture and controller benchmark

Build the baseline, then run `make benchmark-install`. Open **Tools → Moonlight Benchmark** on the paired H700 handheld. It finds the host by mDNS and runs two 42-second Desktop sessions at 720 × 480, 60 FPS requested, 8 Mbps, and H.264. The first mode decodes on Moonlight Common C's video receive thread. The second uses its separate decoder thread and bounded queue. The second session requests that the Desktop app close on exit.

Play the motion clip on the display being captured while both sessions run. Check that display's resolution and refresh under Windows **Settings → System → Display → Advanced display**. While the stream is active, open `joy.cpl`, select the streamed controller, and check **Properties → Test** while pressing the handheld D-pad and face buttons. Save the output of `make benchmark-logs` once both sessions finish.

For a measured playback source, run `make benchmark-fixture` followed by `python3 scripts/serve-capture-meter.py MAC_IP WINDOWS_IP`. Open `http://MAC_IP:8766/capture.html` in the Windows browser, move it to the active virtual display, and select **Play fullscreen**. The server records only the browser's frame counters, playback position, and screen geometry in `diagnostics/phase2-host-playback.jsonl`. Stop it with Ctrl+C when done.

## Phase 3 standalone hardware test

```sh
make cedar-runtime
make cedar-probe
make benchmark-fixture  # only if the motion fixture is absent
make cedar-test
```

`cedar-runtime` uses the pinned official TrimUI Smart Pro v1.1.1 archive (about 240 MiB). It verifies the archive, embedded firmware image, and ten decoder libraries before retaining the libraries in ignored `build/phase3/vendor`. It reads the image with unprivileged `debugfs` in Docker. An already downloaded archive can be placed at `build/phase3/firmware/trimui_tg5040_20251128_v1.1.1.zip`. [TrimUI firmware release](https://github.com/trimui/firmware_smartpro/releases/tag/v1.1.1)

`cedar-probe` builds the pinned GPL-3.0-or-later Moonlight TSP tool with the local patch and the H700 toolchain. `cedar-test` requires USB ADB. It stages the probe, hashed runtime, and 120-frame H.264 sample under a verified handheld `/tmp` directory. The headless test drains the decoder and compares the full NV12 output with FFmpeg. It removes the handheld staging directory and saves raw logs and buffers under ignored `build/phase3/test.*`. Set `CEDARC_LIB_DIR` to point to another copy of the same verified runtime.

Run `make cedar-soak` after building the probe to check buffer lifecycles. It opens and closes 20 decoders inside one process, then runs a second decoder continuously for 90 seconds. The command checks decoded frame counts and whether the process returns to its initial number of descriptors and threads after each close. It also logs process RSS, CMA free memory, and ION heap counters to `build/phase3/soak.*`.

### Live Cedar development stream

```sh
make baseline
./scripts/baseline-device.sh stream HOST Desktop
MOONLIGHT_DECODER=ffmpeg ./scripts/baseline-device.sh stream HOST Desktop
```

The live helper stages the verified libraries from `build/phase3/vendor` or `CEDARC_LIB_DIR` under the session's temporary directory. With that runtime it selects the Cedar backend for the verified 720 × 480 60 FPS H.264 request and uses the separate decode thread. An unavailable runtime selects FFmpeg. A Cedar initialization or picture failure selects FFmpeg for the session, and picture failures request an IDR when necessary. Set `MOONLIGHT_TEST_SECONDS` for a longer development run. The distribution runtime contains the GPL Cedar adapter and its attribution. The proprietary libraries come from the local extraction step.

## Phase 4 latency baseline

Start `python3 scripts/serve-capture-meter.py MAC_IP WINDOWS_IP`, download `http://MAC_IP:8766/latency.html` on Windows, and open the downloaded HTML in the browser. The local file provides the secure context for its Gamepad API. [Gamepad specification](https://www.w3.org/TR/gamepad/)

Run each command separately, using the same Windows display and fixture. Check the stream log's `Video decoder` and `Video delivery` lines before comparing trials.

```sh
MOONLIGHT_TEST_SECONDS=120 MOONLIGHT_TEST_QUEUED=1 ./scripts/baseline-device.sh stream HOST Desktop
MOONLIGHT_TEST_SECONDS=120 MOONLIGHT_TEST_QUEUED=1 MOONLIGHT_DECODER=ffmpeg ./scripts/baseline-device.sh stream HOST Desktop
```

See [the button-to-screen protocol](BENCHMARKS.md#button-to-screen-baseline) for the camera setup and scoring. Keep raw videos, trial data, and browser event exports under ignored `diagnostics/` or `build/`.

### Cedar NV12 comparison

Use the offline replay to compare copy and upload costs with identical Cedar-decoded frames. The replay uses the installed Mali SDL renderer and reports copy, texture upload, and draw through SDL present return separately. See the method and local artifacts in [the controlled replay results](BENCHMARKS.md#cedar-nv12-offline-replay).

Moonlight Benchmark 0.2.0 also runs a camera-free live comparison. With the baseline and verified Cedar runtime built locally, run `rtk proxy make benchmark-update` for an installed Pak or `rtk proxy make benchmark-install` for a fresh install. Verify the installed client and timing tool with `rtk proxy ./scripts/benchmark-device.sh check`.

Run each pass separately after the operator confirms readiness. Play the same looping motion fixture fullscreen on the captured Windows display for both passes. Each pass requests 720 × 480, 60 FPS, H.264, and 8 Mbps with queued Cedar and VSync off, then requests that the host close Desktop. Supply the same host explicitly for both passes on a LAN with multiple paired PCs.

```sh
rtk proxy mkdir -p build/benchmark/nv12-ab
rtk proxy ./scripts/benchmark-device.sh pass planar
rtk proxy ./scripts/benchmark-device.sh logs planar > build/benchmark/nv12-ab/planar.log
rtk proxy ./scripts/benchmark-device.sh pass nv12
rtk proxy ./scripts/benchmark-device.sh logs nv12 > build/benchmark/nv12-ab/nv12.log
rtk proxy python3 scripts/analyze-nv12-benchmark.py build/benchmark/nv12-ab/planar.log build/benchmark/nv12-ab/nv12.log
```

The report verifies the active upload path, decoder, renderer, and engine hash. It compares client CPU use over the full process, stage mean times and p95 buckets, frame rates after the first 10 seconds, and video drops and errors. These are software measurements through SDL present return. Keep the logs under distinct names for repeated comparisons.

For a live software comparison, build with `make baseline` and use the same moving fixture, bitrate, and VSync setting in both passes. Wait for the tester to confirm readiness before starting each stream. Check that both logs show Cedar, queued delivery, and the requested `Cedar texture upload` mode.

```sh
MOONLIGHT_TEST_SECONDS=120 MOONLIGHT_CEDAR_UPLOAD=planar ./scripts/baseline-device.sh stream HOST Desktop
MOONLIGHT_TEST_SECONDS=120 MOONLIGHT_CEDAR_UPLOAD=nv12 ./scripts/baseline-device.sh stream HOST Desktop
```

NV12 is opt-in in the development stream helper and in Moonlight Preview 0.0.18 or later via **NV12 (Cedar)**. The renderer must advertise native NV12 and expose `SDL_UpdateNVTexture` to use the NV12 texture path. The Cedar callback copies each picture into a refcounted frame so it can return the decoder's buffer before handing pixels to SDL. NV12 keeps the interleaved chroma intact through that copy. The stream log reports the active Cedar upload mode and separate timings for the decode callback, texture upload, and render/present call.

### Cedar VSync comparison

Build with `make baseline`. Wait for the tester to confirm readiness before starting each pass. Use queued Cedar with planar YUV420 and the same 720 × 480, 60 FPS, 8 Mbps stream and Windows fixture in both passes.

```sh
MOONLIGHT_TEST_SECONDS=150 MOONLIGHT_CEDAR_UPLOAD=planar SDL_RENDER_VSYNC=1 ./scripts/baseline-device.sh stream HOST Desktop
MOONLIGHT_TEST_SECONDS=150 MOONLIGHT_CEDAR_UPLOAD=planar SDL_RENDER_VSYNC=0 ./scripts/baseline-device.sh stream HOST Desktop
```

Check each log's `SDL VSync` line for the hint and renderer flag. For GLES2 it also reports the swap interval. An enabled renderer flag with a zero swap interval can indicate SDL is simulating VSync. Record 20–25 taps per pass in 240 FPS Slow motion and watch the moving marker for tearing or uneven motion. Compare the click-to-screen distribution and steady-state frame counts. [SDL renderer configuration](https://wiki.libsdl.org/SDL2/SDL_HINT_RENDER_VSYNC)

### Software latency trace

Build with `make baseline`. Start the fixture server and download `/latency-calibrated.html` from Windows. Open the newly downloaded `controller-latency-calibrated.html` file. Once the stream is ready, move the fixture onto the virtual display and select **Start fullscreen**. The page draws an idle calibration marker with ID 0. For a run with the Windows observer, wait for its **Fixture ready** confirmation before continuing. Tap A once to bind and release it. The first binding press produces no trial. For a run with the observer, confirm the first scored tap matches on Windows before taking the rest. Take 20–25 separate taps about a second apart. Exit fullscreen after the run and use **Save events** to export `moonlight-trace-events.json` to `diagnostics/`.

Use the normal ready check for this hands-on run. The test uses Cedar at 720 × 480 and expects the virtual display to show the full fixture at that resolution.

```sh
MOONLIGHT_TEST_SECONDS=150 MOONLIGHT_TEST_TRACE=1 MOONLIGHT_CEDAR_UPLOAD=planar SDL_RENDER_VSYNC=0 \
    ./scripts/baseline-device.sh stream HOST Desktop > build/phase4/cedar-latency-trace.log 2>&1
python3 scripts/analyze-latency-trace.py build/phase4/cedar-latency-trace.log \
    --browser-events diagnostics/moonlight-trace-events.json --csv build/phase4/cedar-latency-trace.csv
```

Check for `Latency trace: evdev_clock=monotonic`, Cedar, and the expected `SDL VSync` state. The analyzer also runs with only the handheld log. The browser export verifies trial numbers and adds browser poll and flash-request timing.

The same trace flag enables the SDL loop breakdown. Confirm that the startup line shows `sdl_watch=1 sdl_spans=1` and keep the log through the session's clean exit. The client buffers event-watch timestamps and the main thread's wait, texture upload, render copy, and present call intervals. It writes them at shutdown. The analyzer reports input delay before and after the SDL watch and how much of the physical press-to-dispatch interval overlapped each call. Keep this comparison at 150 seconds or less to stay within the bounded trace buffer.

For the dedicated controller reader comparison, use the same camera-free fixture with `MOONLIGHT_INPUT_BEFORE_RENDER=1` in both passes and set `MOONLIGHT_DEDICATED_READER=1` for the dedicated pass. Confirm `Controller reader: dedicated (evdev)` in that log. Keep Cedar planar, VSync off, and the 120-second timing used by the current Preview baseline. Exclude the binding press and score 50 A-button taps. Use the direct difference between `kernel_us` and `input_us` in each successful `Latency input` record, then calculate the nearest-rank p95. The dedicated reader records the timestamp from the event it handled.

#### Windows capture observer

The Windows Codex chat built `controller-capture.exe` under `diagnostics\controller-capture\out` in the Windows project directory. Coordinate this observer with the handheld stream after the tester confirms readiness. Launch it in the Windows browser's user session. It can wait for the virtual display to appear. Use the Windows README for the build and the display and controller inventory commands.

```powershell
$probe = Join-Path $env:USERPROFILE 'Documents\NextUI\Moonlight Pak\diagnostics\controller-capture'
& "$probe\out\controller-capture.exe" --monitor auto --slot 0 --button B --wait-display 120 --wait-controller 45 --seconds 120 --out "$probe\out\cedar-joint-05.csv"
```

The handheld's physical A button was SDL button 1 in the previous run, which Moonlight forwards as logical B. The rebuilt probe explicitly loads desktop XInput 1.4 from Windows System32 and waits for the selected slot. Automatic display selection requires a unique active 720 × 480 at 240 Hz display. If several match, use the virtual display's GDI name from `--list-displays`. Use the calibrated fixture fullscreen at trial 0. Wait for **Fixture ready**, bind A with one unscored tap, then make one scored tap. Continue with the full set only after the observer prints **Pilot ready** with a matched B edge and WGC trial ID.

Save the observer's CSV with the browser and handheld data for the same run. Add `--windows-capture diagnostics/cedar-joint-05.csv` to the analysis command. Only trials with a unique observer edge match contribute Windows timing. If the probe rejects a raw WGC compositor timestamp, it can pair the marker to its capture callback instead and leaves the compositor latency blank. The Windows and handheld intervals use their own clocks and are joined by trial ID. Check capture and received frame rates against the previous run because the observer adds a second capture session.

#### Launch the Windows probe over SSH

The Windows task `Moonlight-Capture-Probe` uses the signed-in operator's interactive user token and has no automatic trigger. The December 3, 2026 smoke check launched `--self-test-wgc` in console session 1, recognized calibration ID 0 and marker 53 using callback timing, and exited successfully. The self-test log is in `build/phase4/ssh-interactive-self-test.log`. [Windows interactive task logon](https://learn.microsoft.com/en-us/windows/win32/taskschd/ne-taskschd-task_logon_type)

The first live pilot, `cedar-joint-06`, matched its scored trial on Windows and the handheld. The task uses a fresh output name for each pass. Keep Windows logged into the console and open `controller-latency-calibrated.html` from the probe's `out` directory in Firefox. The staged file matches `phase4/controller-latency.html`. Start the task only after the operator confirms readiness for the streamed test.

```sh
rtk proxy ssh moonlight-windows 'schtasks.exe /Run /TN Moonlight-Capture-Probe'
```

Read the run's `out/<name>.console.log` over SSH for fixture and pilot messages. Preserve the stream through the recording window so the observer can flush its CSV. Then pull the CSV and check the run's `out/<name>.stderr.log` if the task reports a failure. Substitute the Windows profile directory in the transfer command for the first pilot.

```sh
rtk proxy scp 'moonlight-windows:C:/path/to/Documents/NextUI/Moonlight Pak/diagnostics/controller-capture/out/cedar-joint-06.csv' build/phase4/cedar-joint-06-windows.csv
```

The task action checks for existing CSV and console logs before launching the probe.

#### Input-before-render comparison

Build once with `rtk proxy make baseline`. Use `MOONLIGHT_INPUT_BEFORE_RENDER=0` for the control and `1` for the variant with the same binary. The variant pumps SDL once after receiving the frame event and handles up to 16 queued events in order before taking the latest pending frame. The decoder can replace the pending frame during that batch. The on-device synthetic check used the installed SDL 2.28.5 and the production event loop with a stub renderer and input handler. It verified press and release order, the 16-event cap, and quitting before presentation. See `build/phase4/input-before-render-test/device.log`. [SDL event queue source](https://github.com/libsdl-org/SDL/blob/release-2.28.5/src/events/SDL_events.c)

The first comparison ran the control first. For the reverse-order repeat, run with input-before-render enabled first, then regular scheduling. Use a fresh Windows task output name, handheld log, and reloaded fixture for each pass. Keep `MOONLIGHT_TEST_SECONDS=150 MOONLIGHT_TEST_TRACE=1 MOONLIGHT_CEDAR_UPLOAD=planar SDL_RENDER_VSYNC=0` and confirm the log shows Cedar, planar upload, swap interval 0, and the requested `SDL input before render` state. Collect about 25 scored taps in each pass. Compare kernel-to-dispatch median and p95, kernel-to-present-return latency, rendered FPS during active fullscreen windows, and dropped frames.

### Moonlight Next frontend

The frontend uses the pinned H700 toolchain and Apostrophe at `5ed3f74`. The build fetches that revision, applies the local frontend patches, and includes the MIT notice. It links to the SDL2, SDL2_ttf, and SDL2_image libraries supplied by NextUI. Build the baseline engine before installing or updating the Pak. [Pinned Apostrophe source](https://github.com/Helaas/Apostrophe/tree/5ed3f74abc89c94848afa08b77d416ee544b1571) · [Settings subtitle patch](../phase5/apostrophe-options-subtitle.patch) · [Frontend controls and loading patch](../phase5/apostrophe-frontend-controls.patch)

```sh
rtk proxy make baseline
rtk proxy make frontend-install
rtk proxy make frontend-discover
rtk proxy make frontend-check
```

`frontend-install` creates **Tools → Moonlight Next** on a fresh card. Run `rtk proxy make frontend-update` to replace an existing Moonlight Preview or Moonlight Next installation. Both commands include the baseline engine and, when present, the locally extracted Cedar runtime after verifying its SHA-256 manifest. The saved PCs, streaming settings, pairing identity, and mouse speed stay in `Moonlight/` under NextUI userdata. The update carries over any Pak-local `host` and `host-label` files used for a preconfigured PC. `frontend-discover` scans the LAN over USB, and `frontend-check` lists apps on the first saved host.

Use **Add PC** to scan or enter a host address. For a new pairing, enter the four-digit handheld PIN in Vibepollo's **PIN** page. The Pak saves the PC after the engine confirms pairing. Keep private keys under NextUI userdata.

Open **Settings** to set defaults for all PCs. On a saved PC, press **X · Customize** to choose specific values in **PC Settings** or select **Default** to inherit the current global value. Choose a bitrate preset at 4, 8, or 12 Mbps, or enter a custom value from 1,000 to 30,000 kbps. **Start** saves either screen. The factory settings request 720 × 480, 60 FPS, H.264, and 8 Mbps, with planar upload, VSync off, and Cedar when available. The decoder setting can force FFmpeg. `frontend-check` prints the effective settings for the first saved PC.

Choose the Windows PC and an app. Use **Start + Select + L1 + R1** to end the host session and return to the app list. Back out to NextUI with **B**. The engine log includes the requested bitrate, decoder, frame rates, dropped frames, sequence gaps, and latest network RTT estimate. For long runs, read the tail of the handheld log over ADB because Cedar emits per-frame diagnostics. `rtk proxy make frontend-logs` reads the full latest launcher and engine output.

For a clean handheld check, launch a staged copy of the Pak with `USERDATA_PATH` set to a verified temporary directory or a directory inside the test Pak. Add and pair the test PC from that copy. The installed Pak keeps its own userdata.

With SDL2, SDL2_ttf, and SDL2_image available through `pkg-config` on the Mac, `rtk proxy make frontend-preview` opens a 720 × 480 window with sample apps. Navigate with the arrow keys and use **A** to confirm and **B** to go back.

### Handheld testing workflow

The tester observed that when a stream starts from the console, the open NextUI menu or Pak can still respond to buttons and flicker over the video. Opening the Developer Pak first lets ordinary gameplay inputs work for quick checks, but **B** closes Developer. A Pak opened from **Tools** goes through NextUI's normal launch and return sequence. [Pinned H700 launcher](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/skeleton/SYSTEM/h700/paks/MinUI.pak/launch.sh#L137-L168)

1. Run `rtk proxy make frontend-test-deploy` to build and install **Moonlight Test** alongside Moonlight Next over USB ADB. Rerun it to refresh the test build after exiting Moonlight. Both Paks use the same source and launcher. Moonlight Test stores its settings and pairing identity under `$USERDATA_PATH/MoonlightTest` and writes `$LOGS_PATH/moonlight-test.txt`. Pair the test client separately the first time.
2. Launch **Tools → Moonlight Test** for UI and overlay checks, **B**, **M**, volume, power, and any button chord. Check both SDL and the dedicated evdev reader when a change affects both paths. Use the console with Developer open only for quick checks of ordinary gameplay inputs. Follow the [ready handshake](../AGENTS.md#hands-on-testing) for each pass that needs the tester.
3. Once the full batch passes in **Moonlight Test**, bump the version once in the root `pak.json` and deploy the entire batch to **Moonlight Next**. Smoke-test the normal Tools launch, streaming, and return to NextUI.

Use `rtk proxy make frontend-test-check` for an unattended check of the test profile and `rtk proxy make frontend-test-logs` to read the latest test launch log over ADB.

For the keyboard check, start Desktop from **Moonlight Test** with a blank text editor focused on the PC. Open **M → Keyboard** and verify the black panel and gray **Enter input** placeholder over the editor. Build a draft with `hello` and **Ctrl + A**, then press **Y**. Check that it finishes the group without moving the selected key. Verify the editor stays unchanged while composing, then press **Start**. Confirm that Moonlight returns to the stream and `hello` appears selected on the PC, with both `l` characters. Open the composer with **M + L1**, add a character, then press **B**. Confirm that Moonlight returns to the stream and the editor is unchanged. Repeat with the other controller reader after a fresh ready signal.

### Verify streaming settings

Change a global streaming option, open **Mouse Mode**, and change the pointer. Press **Start** from Mouse Mode. Verify that PC selection opens directly and that reopening Settings shows both values. Repeat with **B** from Mouse Mode and **Start** from Settings to check that backing out of a submenu keeps its changes in the draft.

Use `rtk proxy make frontend-preview` to check the menus with in-memory settings. On the regular handheld Pak, `rtk proxy make frontend-check` prints the first saved PC's effective settings and lists its apps. For a clean or migration test, use the staged Pak's `launch.sh --check` with `USERDATA_PATH` pointing to an empty directory or a directory with an older `Moonlight/hosts.tsv` fixture. To check a specific PC in a multi-PC fixture, place it first. Use a separately paired test client for live checks. A newly paired Vibepollo client may need **Launch applications** in **Client Management**.

1. Save a global bitrate of 12 Mbps and leave a PC on **Default**. Verify 12,000 kbps, then set that PC to 4 Mbps and verify 4,000 kbps. A second PC on **Default** should still resolve to 12,000 kbps.
2. Use **Restore defaults** in **PC Settings** and press **Start**. Verify that the PC resumes inheriting 12,000 kbps. Repeat with a different override and use **B** to verify the saved choice is retained.
3. Use **Restore defaults** in global **Settings** and press **Start**. Verify the factory 8,000 kbps on an inheriting PC and verify that a PC with an explicit bitrate keeps its value.
4. For a live Desktop pass, compare the engine's `Stream 720 x 480, 60 fps, … kbps` log line with the expected bitrate and confirm the exit status. Follow the [handheld test handshake](../AGENTS.md#hands-on-testing) for each pass.

For frame rate checks in **Tools → Moonlight Test**, use **1x Native** and leave the PC frame rate on **Default**. Select **30 FPS** globally and save. After the ready signal, open Desktop and verify the engine’s `Stream` line requests 30 FPS and the decoder is FFmpeg. Use fresh ready signals for a PC override, the other fixed rates and Auto. Compare Auto’s displayed target with the request and verify **Default** restores inheritance. Keep motion on screen when checking delivered FPS. The requested rate alone does not establish the actual display mode or delivery rate.

For a native resolution check, open **Tools → Moonlight Test** and check **Settings → Stream resolution** and **X · Customize**. An existing fixed choice stays fixed. Save **1x Native** globally and **Default** on the PC. Verify the displayed size matches the panel. Run Desktop once per multiplier with a fresh ready signal each time. Check the requested, decoded, and output sizes in the test log before relaunching. On the RG34XX-SP expect 720 × 480, 540 × 360, and 360 × 240 requests with the same 720 × 480 output. Repeat on another H700 model using its own display dimensions.

For a scaling check, start Desktop from **Tools → Moonlight Test** with 640 × 480 and **Fit Height** on the RG34XX-SP. Repeat with 768 × 432 and then 1280 × 720 using **Fit Width**. Check the Windows virtual-display mode and the engine's `Stream`, `Decoded video`, and `Video scaling` lines. Open and close the overlay to check that the bars and picture position stay consistent. Record the effective decoder and presented FPS while the host shows continuous motion. Repeat on each target model at its own output size.

### Test the dedicated reader on other H700 models

The RG34XX-SP shows **Dedicated controller reader** by default. To expose the setting on another H700 model, create the marker under Moonlight's NextUI userdata over USB ADB.

```sh
adb shell 'mkdir -p /mnt/SDCARD/.userdata/h700/Moonlight && touch /mnt/SDCARD/.userdata/h700/Moonlight/enable-experimental-controller-reader'
```

Reopen Moonlight Next and set **Dedicated controller reader** to **On** in **Settings** or **PC Settings**. The engine still requires a matching built-in controller layout. Check the stream log for `Controller reader: dedicated (evdev)` or `Controller reader: SDL fallback`. The marker stays in userdata across Pak updates.

To hide the setting again on that model, remove the marker and reopen Moonlight Next.

```sh
adb shell 'rm -f /mnt/SDCARD/.userdata/h700/Moonlight/enable-experimental-controller-reader'
```

### Local install archive

`rtk proxy make frontend-package` builds `build/Moonlight.Next.pak.zip` and prints its SHA-256. The ZIP contains the Pak files at its root, with the same `pak.json` as the repository. Its filename matches `release_filename`, and the GitHub release tag matches `version`. For a manual install, extract the ZIP into `Tools/h700/Moonlight Next.pak` on a NextUI card, then open **Tools → Moonlight Next**. Use the [USB ADB workflow](#moonlight-next-frontend) for development installs. [Pak Store release conventions](https://github.com/LoveRetro/nextui-pak-store#i-want-my-pak-in-pak-store)

The archive contains the two ARM64 executables, their bundled shared libraries, the controller database, and license notices. It uses FFmpeg on a clean installation. Local Cedar libraries, installed firmware files, paired hosts, pairing keys, and diagnostics are omitted. Copy the Pak directory as a unit so its executable files and matching libraries stay together.

`SOURCE.txt` points to the matching GitHub release. Attach the corresponding source archive named there alongside the Pak ZIP.

Versions 0.0.11 and 0.0.12 were extracted under verified handheld temporary directories and checked with fresh userdata. The frontend reported no saved PCs, and the installed loader resolved both binaries against the archive and NextUI's system libraries. The 0.0.12 archive also passed a live Desktop stream with FFmpeg. [Live archive results](BENCHMARKS.md#install-archive-streaming) · [Distribution notes](RESEARCH.md#phase-6-package-provenance)

The live archive check used the extracted Pak with a temporary copy of the saved host list and the existing pairing identity. It listed all four host apps before the stream. The test entry and its log were archived after the clean disconnect.

If Moonlight Next fails to start on the verified H700 firmware, use `rtk proxy make frontend-check` for the ADB-installed build and check `/mnt/SDCARD/.userdata/h700/logs/moonlight-next.txt` for the most recent launch. If an interrupted stream leaves a host session resumable, reopen the same app and use **Start + Select + L1 + R1** to end it cleanly.

### Live audio recovery check

The Windows project has `diagnostics/moonlight-audio-sync.mp4`, a 90-second clip with a simultaneous center flash and tone every two seconds. Start a Desktop stream after the operator confirms readiness. Play the clip fullscreen on the streamed display at a location with reliable Wi-Fi and check several pulses. Reproduce the weak-signal condition, return to good coverage, and check the pulse alignment again. End the stream cleanly and read the `Audio summary` line from the handheld log for concealed blocks, queue resets, and peak queued bytes. Restarting the stream before collecting those observations would reset the queue and lose the recovery measurement. [Playback queue bench results](BENCHMARKS.md#sdl-audio-playback-queue-recovery)

For a playback period comparison, open **Tools → Moonlight Test**, highlight the PC, use **X · Customize → Audio period**, and press **Start** to save. Compare **4096 samples** and **1024 samples** with a new ready signal before each pass. Use the same content, duration, stream settings, volume, and Wi-Fi location. Listen for relative delay, clicks, and gaps. End each stream cleanly and capture the test Pak log before relaunching it. Compare the negotiated period, SDL queue percentiles, concealed blocks, queue resets, and logged ALSA underruns. [Live comparison](BENCHMARKS.md#live-playback-period-comparison)

### Live lid test

Set **Session on sleep** to **End** for the saved PC. After the operator confirms readiness, start Desktop from **Tools → Moonlight Test** on good Wi-Fi, using regular input scheduling. Confirm audio and video, then close the lid for about ten seconds while the handheld is unplugged from USB. Reopen the lid. A short power press is available if the system stays asleep. Check that the app list is usable, then reconnect USB and read the handheld log for lid detection, engine teardown, the NextUI suspend return status, and frontend initialization. Confirm the paired host ended Desktop before starting a second stream. Then reopen Desktop to check picture, audio, and controller response.

### Live power-button test

Use **Tools → Moonlight Test** and the same saved PC and app for both passes. Set **Session on sleep** to **Resume** in global Settings and leave the saved PC on **Default**. After the operator confirms readiness, start Steam Big Picture. With the lid open and USB disconnected, briefly press and release **Power** during the stream. Confirm the handheld suspends. Press **Power** again and verify picture, audio, and controls resume automatically. Reconnect USB and run `rtk proxy make frontend-test-logs` to check the suspend helper and the engine's resume log.

Set the saved PC's override to **End** and repeat with a fresh ready signal. After wake, verify the selected app is still highlighted and the app list appears immediately, with no **Reconnecting to PC** screen. Verify the host confirmed the session ended. Use paired host status when available to verify the app is idle. Follow the same procedure with the lid if testing lid-triggered suspend.

### Live crash test

After the operator confirms readiness, use **Tools → Moonlight Test** on good Wi-Fi with USB connected. Open Desktop and play the flash-and-beep clip on the streamed display. Verify the engine log and take a resource snapshot before streaming, during streaming, after the forced exit, and after the final disconnect. The local helper is `build/phase6/live-crash/check.sh`. Set it up to target the test Pak before the run. Its `snapshot` action reads ION, CMA, PCM, mixer controls, the framebuffer, and Moonlight process state. Its `crash` action verifies that the expected frontend owns the only Moonlight Desktop engine before sending `SIGKILL`.

Check that the frontend shows the stream error. Before dismissing it, verify that the PCM device is closed and that the digital playback gain and mixer fingerprint match the pre-stream values. Confirm that the app list returns after dismissal. Open Desktop again, verify restored picture, sound, and controls, and exit with the normal disconnect chord. Confirm that the paired host is idle, compare final resource counters with the pre-stream snapshot, and back out to NextUI.
