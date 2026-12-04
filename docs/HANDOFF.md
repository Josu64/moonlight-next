# Moonlight Pak handoff

Updated December 4, 2026. Start with [AGENTS.md](../AGENTS.md), the [development plan](../DevelopmentPlan.md), [hardware findings](HARDWARE.md), and the [roadmap](ROADMAP.md).

## Resume here

**The regular Moonlight Preview Pak on the RG34XX-SP was updated to 0.0.25 on December 4.** The installed frontend loaded its existing profile, listed four apps from the paired PC, and resolved the controller layout to the Xbox default. [Settings controls](UI.md#streaming-settings-and-session-summary) · [Live archive results](BENCHMARKS.md#install-archive-streaming)

1. **Mac-to-Windows SSH and SCP were verified on December 3.** Use the SSH alias recorded in the local machine notes. The alias checks the Ed25519 host key verified against the fingerprint shown on Windows. The SSH check authenticated with the dedicated key, and the Windows observer CSV transferred byte for byte.
2. If SSH times out, compare the Windows LAN address with the local SSH alias configuration. The Windows firewall rule `Moonlight-SSH-From-Mac` permits inbound TCP 22 from the Mac's configured LAN address.
3. Keep the main Codex chat on the Mac for USB ADB and use SSH for Windows commands, builds, and log transfer. The on-demand Windows task `Moonlight-Capture-Probe` passed its owned-window WGC self-test and the `cedar-joint-06` live pilot. The first scored trial matched in Windows and on the handheld. Assign a fresh output name before starting another run. The calibrated fixture is staged in the probe's Windows `out` directory. [SSH probe runbook](BUILD.md#launch-the-windows-probe-over-ssh)

## Streaming settings

- Open **Settings** from the host list to set global defaults. Use **X · Customize** on a saved PC to set overrides. **Default** in PC Settings follows the global value for that setting. [Settings controls](UI.md#streaming-settings-and-session-summary)
- **Restore defaults** stages a reset in the current screen. For a PC it clears that PC's overrides. For global settings it restores the factory values. Press **Start** to save or **B** to discard. [Settings architecture](ARCHITECTURE.md#streaming-settings)
- **Controller layout** is global. Choose **Nintendo (BAYX)** to send the built-in pad's printed face-button letters or **Xbox (ABXY)** to use Xbox positions. The 0.0.25 macOS frontend check exercised Save, Cancel, Restore defaults, and both values through the engine launcher. The H700 check injected SDL and evdev events on the RG34XX-SP and inspected the outgoing button flags for both layouts. A live Steam check is pending. [Controller input architecture](ARCHITECTURE.md#dedicated-h700-controller-reader)
- The 0.0.23 reset checks exercised **Start**, **B**, and two independent PC profiles in the macOS preview. The H700 build loaded the resulting fixture.
- Run `rtk proxy make frontend-check` to list apps and print the effective settings for the first saved PC. Use isolated userdata for clean-start, migration, and reset checks. [Verification steps](BUILD.md#verify-streaming-settings)

**Moonlight Settings Test 0.0.22** is staged under **Tools** with separate userdata. The tester paired it on December 4, enabled **Launch applications** for the new client in Vibepollo, and streamed Desktop at the inherited 12 Mbps bitrate. Two follow-up streams requested 4 Mbps with a PC override and 12 Mbps after returning the PC to **Default**. All three streams exited with status 0. Logs go to `test-data/logs/moonlight-preview.txt` inside the test Pak. [Live settings check](UI.md#streaming-settings-and-session-summary)

## Dedicated controller reader

- In **Tools → Moonlight Preview**, highlight the PC, press **X · Customize**, set **Dedicated controller reader** to **On**, and press **Start** to save. It starts off at the factory defaults and applies on the next stream. From 0.0.22, **Settings** sets the value for PCs that inherit it. **Input before render** is a separate setting. [Streaming settings](UI.md#streaming-settings-and-session-summary)
- Confirm `Controller reader: dedicated (evdev)` in the engine log. A line containing `Controller reader: SDL fallback` means SDL handles the built-in controller for that session from that point. Both startup and connection-loss fallback matter when interpreting a trace. [Reader architecture](ARCHITECTURE.md#dedicated-h700-controller-reader)
- The 50-tap camera-free run measured **0.545 ms p95** from the Linux button event to successful Moonlight input submission, down from **15.737 ms** on the earlier SDL baseline with **Input before render** enabled. All 50 taps were below 1 ms and matched their video responses. The separate SDL present-return timing ends at software presentation. Gameplay feedback is pending from hands-on testing. [Dedicated reader benchmark](BENCHMARKS.md#dedicated-controller-reader-comparison)
- For a comparison, use the camera-free controller fixture and the development stream helper with `MOONLIGHT_DEDICATED_READER=0` for SDL and `1` for evdev. Keep `MOONLIGHT_INPUT_BEFORE_RENDER=1` and the same video settings in both passes. Use Xbox layout for the existing fixture, which expects physical **A** to reach XInput as **B**. Capture the engine's startup mode and score the interval between `kernel_us` and `input_us` on successful presses. [Software trace runbook](BUILD.md#software-latency-trace)

## Verified project state

- The target is an RG34XX-SP on Base OS 1.4.0, NextUI `NextUI-20261013-0` at `39a06de`, Linux 4.9.170 AArch64, and glibc 2.35. USB ADB, the build toolchain, and the development smoke Pak work. The streaming client is available both through the temporary benchmark helper and inside the native frontend preview Pak. Distribution packaging is later work.
- Moonlight Embedded 2.7.1 at `33142e5` pairs with Vibepollo 2.18.9 and streams Desktop at 720 × 480, 60 FPS, H.264, 8 Mbps. Picture, stereo audio, and handheld input worked. The host uses WGC and NVENC on a managed 720 × 480 virtual display, observed at 240 Hz. A repeat with continuous motion sustained about 60 FPS through capture and delivery. The original roughly 33 FPS session remains unexplained. [Streaming evidence](BENCHMARKS.md#windows-capture-helper-counters)
- Low-delay Cedar uses the locally extracted, hash-verified TrimUI Smart Pro v1.1.1 runtime. The `IS_MIRACAST_STREAM` flag removed the one-picture hold. The reference decode matched all NV12 pixels against FFmpeg, buffer lifecycle tests passed, and an injected Cedar failure resumed playback through FFmpeg. Keep the vendor libraries in ignored `build/phase3/vendor/`. [Cedar evidence](BENCHMARKS.md#cedar-low-delay-output-and-live-streaming)
- Use **queued Cedar, planar SDL upload, VSync off** as the latency comparison configuration. Native NV12 is available as an opt-in and preserves interleaved chroma through one CPU copy. In the matched camera test, medians were 139.6 ms planar and 141.7 ms NV12. The VSync A/B measured 150 ms median in each mode. [NV12 and VSync results](BENCHMARKS.md#cedar-planar-and-nv12-upload-comparison)

## Earlier input and host-capture measurements

The first input-before-render A/B matched 25 trials per mode. Enabling the bounded input batch reduced kernel-to-dispatch p95 from 43.69 to 14.19 ms and median kernel-to-SDL-present-return from 85.53 to 71.07 ms. Median presentation in the matched active windows was about 59.5 FPS in each pass. The mode remains opt-in. [A/B results](BENCHMARKS.md#input-before-render-comparison)

The calibrated live run matched **all 25 scored taps** across Firefox, Windows XInput/WGC, and the handheld. The fixture uses idle marker ID 0 to confirm **Fixture ready**, then one scored tap to confirm **Pilot ready**. The built-in physical A is reported as SDL button 1 and reaches Windows as logical **XInput B**. Current Windows observer source, build script, and executable are under `diagnostics/controller-capture/` in the Windows project folder.

| Interval | Median | p95 |
| --- | ---: | ---: |
| Handheld kernel event to SDL input dispatch | 6.72 ms | 23.74 ms |
| Windows XInput to WGC callback with the marker | 46.10 ms | 49.50 ms |
| Handheld first video packet to SDL present return | 26.20 ms | 32.31 ms |
| Handheld kernel event to SDL present return | 76.56 ms | 103.48 ms |

SDL present overlapped **85.2%** of the summed handheld input-dispatch interval. In the preceding 26-tap pass, the five slowest dispatches overlapped three present calls each. Those traces motivated **Input before render** and the dedicated reader. Time inside present can include queued GPU work and buffer swap.

Windows compositor timestamps fell outside the observer's validation window, so all 25 Windows measurements use **callback time from a separate WGC capture session**. Vibepollo's 0.80 ms median host processing statistic measures a later, narrower interval. Keep these endpoints distinct from each other and from the earlier roughly 150 ms camera measurements of mechanical click to screen light. [Full results](BENCHMARKS.md#matched-handheld-and-windows-run) · [Joined rows](../build/phase4/cedar-joint-05-analysis.csv)

## Next engineering pass

- The 0.0.11 build passed local tests for settings navigation, migration, persistence, and both engine modes. The installed H700 frontend read the existing profile and an isolated enabled copy and retrieved four apps with each. The temporary test Pak is archived under `.moonlight-input-test-20261203` inside the handheld's H700 Tools directory with both gameplay logs. Filtered logs are under ignored `build/phase6/input-gameplay/` on the Mac. The Windows observer task has the already-used `cedar-input-before-render-control-02` stem.
- The Phase 6 headless Cedar probe recovered its ION allocations after three abrupt exits and decoded the full 120-frame fixture in a fresh process. The FFmpeg archive `build/Moonlight-Preview-0.0.12-h700.tar.gz` passed empty-profile startup, both ELF dependency closures, and a live Desktop stream. The temporary test entry is archived under `.moonlight-package-test-20261203` in the H700 Tools directory. [Decoder abrupt exit](BENCHMARKS.md#cedar-abrupt-process-exit) · [Local archive](BUILD.md#local-install-archive)
- The matching source-preparation bundle is `build/Moonlight-Preview-0.0.12-source-prep.tar.gz`. Its runtime hashes and Ubuntu source package references were verified against the tested build. The live crash repeat logs are in `build/phase6/live-crash/retry/`, and package stream logs are in `build/phase6/package-live/`. Publishing requires maintainer approval.
- To narrow the Windows interval, measure XInput to fixture observation and fixture update to capture with compatible timing on the host. Stock Vibepollo Info logs provide cadence aggregates. The separate WGC observer measures input through its own callback. Isolating each stage in Vibepollo's path needs aligned endpoints from that pipeline.
- Use [the software trace runbook](BUILD.md#software-latency-trace). The Mac entry points are `rtk make baseline`, `rtk ./scripts/baseline-device.sh check`, and `scripts/analyze-latency-trace.py`. Keep raw logs, browser exports, recordings, vendor libraries, and credentials out of Git.

Prepare hands-on tests before ending the turn and wait for a fresh **Ready** before starting each pass. Unattended handheld checks may proceed directly. If ADB disconnects, request a reconnect and continue work that can run locally.
