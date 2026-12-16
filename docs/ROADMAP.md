# Roadmap

## Phase 0 exit criteria

- [x] Verify USB ADB shell and record the Mac's build tools.
- [x] Record firmware, executable ABI and loader, display, video interfaces, library inventory, input enumeration, and audio playback devices on the handheld.
- [x] Run a reproducible read-only probe and save the results locally.
- [x] Identify and review pinned references and licenses. Select the provisional software baseline and order the decoder experiments.
- [x] Identify a concrete container image and target ABI for the first Linux build.

## Phase 1 acceptance

- [x] Pin and run the ARM64 H700 toolchain from macOS.
- [x] Compile and inspect a minimal dynamically linked AArch64 program.
- [x] Execute the verified binary on the handheld from `/tmp` and capture its output and exit status.
- [x] Add repeatable build, deployment, and log commands and deploy the smoke-test Pak.
- [x] Open **Tools → Moonlight** and verify the launcher environment, userdata write, and return to NextUI.

See [BUILD.md](BUILD.md) for commands and the verified toolchain and ELF details.

## Phase 2 acceptance

- [x] Discover the Windows streaming host from the handheld via IPv4 mDNS and verify the GameStream endpoint.
- [x] Build and start the H.264 software client against NextUI's SDL2 on the handheld.
- [x] Pair the handheld with the streaming host and list apps.
- [x] Start a 720 × 480, 60 FPS-requested session, decode 720 × 480 video, and open 48 kHz stereo playback.
- [x] Capture frame counts and network RTT, record the initial presentation rate, and verify client disconnect.
- [x] Confirm visible motion and audible playback on the handheld.
- [x] Verify the Windows virtual capture display mode.
- [x] Verify streamed gamepad response in Windows using `joy.cpl`.
- [x] Run a continuous-motion sample and measure incoming, decoded, and presented frame rates.

## Phase 3 acceptance

- [x] Verify an H700-compatible Cedar runtime, H.264 plugin, and ABI against the installed firmware.
- [x] Decode the prerecorded 720 × 480 H.264 fixture and verify all visible output bytes against software.
- [x] Measure frame availability, CPU, drain, and repeated process cleanup.
- [x] Remove the one-picture delay and verify every output before end-of-stream drain.
- [x] Connect Cedar to the streaming engine and verify automatic fallback to FFmpeg.
- [x] Validate Cedar buffer cleanup across 20 in-process reopen cycles and a 90-second continuous test.
- [ ] Measure end-to-end latency and power against FFmpeg with matched live motion.

## Phase 4 latency baseline

- [x] Prepare a controller-triggered stimulus and high-speed recording protocol.
- [x] Record and compare button-to-screen latency for Cedar and FFmpeg. The 240 FPS click-to-screen baseline measured a 150 ms median for both decoders over 21 taps each. See [the camera comparison](BENCHMARKS.md#december-3-2026-camera-comparison).
- [x] Verify native SDL NV12 color output on the RG34XX-SP and expose an opt-in Cedar upload mode.
- [x] Repeat the Cedar planar and NV12 comparison using fixed-frame replay and software stage timings on the RG34XX-SP. [Controlled replay results](BENCHMARKS.md#cedar-nv12-offline-replay)
- [x] Run both Moonlight Benchmark Cedar upload passes with matched fullscreen motion and compare live client CPU, render timings, and frame pacing at the observed ~34 FPS. [Live Benchmark results](BENCHMARKS.md#live-moonlight-benchmark-nv12-comparison)
- [ ] Repeat the Moonlight Benchmark NV12 comparison with sustained 60 FPS arriving at the handheld throughout both scored passes. After restarting both systems, the two modes matched near 60 FPS for 25 settled seconds. [Restart comparison](BENCHMARKS.md#repeat-after-restarting-the-pc-and-handheld)
- [x] Measure direct NV12 upload against a fresh Cedar planar run. The 240 FPS medians were 141.7 ms for NV12 and 139.6 ms for planar. See [the upload comparison](BENCHMARKS.md#cedar-planar-and-nv12-upload-comparison).
- [x] Compare VSync on and off with queued Cedar, planar upload, and the same controller fixture. Both measured a 150 ms median at 240 FPS. See [the VSync comparison](BENCHMARKS.md#cedar-vsync-comparison).
- [x] Trace button input through the Windows fixture and back to SDL presentation in a live session. All 30 trials matched, with an 89.26 ms median from kernel input to SDL present return. See [the software trace results](BENCHMARKS.md#software-latency-trace).
- [x] Run the SDL loop and Windows capture probes together. All 25 trials matched, with a 46.10 ms median from Windows input observation to the WGC callback. SDL present overlapped 85.2% of the summed handheld input dispatch wait. See [the matched run](BENCHMARKS.md#matched-handheld-and-windows-run).
- [x] A/B the bounded SDL input batch before rendering. The test build passed the event-ordering check on the handheld. The first comparison matched 25 taps per mode and reduced dispatch p95 by 29.50 ms. See [the comparison results](BENCHMARKS.md#input-before-render-comparison).
- [x] Measure the 5 ms input submission target against the current SDL path with **Input before render** enabled. The 50-tap Preview engine baseline measured 15.737 ms at p95. [Current Preview input baseline](BENCHMARKS.md#current-preview-engine-input-baseline)
- [x] Repeat the 50-tap software trace with the opt-in dedicated controller reader. It reached 0.545 ms at p95 from the Linux event to Moonlight input submission. [Dedicated reader benchmark](BENCHMARKS.md#dedicated-controller-reader-comparison)
- [x] Measure the combined low-latency configuration on Moonlight Next 0.3.5. All 25 taps matched, with a 45.75 ms mean from the Linux button event to SDL present return. [December 12 live software trace](BENCHMARKS.md#december-12-moonlight-next-035-live-software-trace)

## Phase 5 native frontend

- [x] Build and install the H700 frontend preview and list apps from the paired Windows PC using the deployed client.
- [x] Verify the Desktop flow from the native frontend through stream exit and return to the app list.
- [x] Verify that the live Desktop disconnect chord clears the resumable session on Windows. The paired host reported idle after the live test.
- [x] Build and install host discovery, manual address entry, PIN setup, and a saved host list. Verify migration and paired versus unpaired host status on the device.
- [x] Complete a live PIN pairing from an isolated test identity and verify a fresh frontend process loads the saved PC and its app list.
- [x] Build and install per-PC streaming settings and a post-session performance summary.
- [x] Verify a changed profile persists and the summary reports a live handheld session. The 4 Mbps Desktop run confirmed the engine request and the on-device Cedar summary.
  - **Input before render** is available per PC in version 0.0.11. [Optimization notes](CEDAR_OPTIMIZATION.md#input-before-render)
- [x] Add global streaming defaults and per-PC overrides. A scripted macOS UI check covered custom bitrate, saving and canceling, and restoring inheritance. The H700 frontend loaded empty, legacy, inherited, and overridden data in isolation.
- [x] Pair from the clean Moonlight Settings Test Pak and confirm the live Desktop requests for the 12 Mbps global bitrate, a 4 Mbps PC override, and a return to 12 Mbps after selecting **Default**. [Settings controls](UI.md#streaming-settings)
- [x] Show PC names in the saved list and the address and name on the connection screen. Verify the named and address-only cases in the macOS preview and stage the candidate in Moonlight Test. [Host setup](UI.md#host-setup)
- [x] Repair legacy and address-only PC labels from discovery. Verify recovery with live mDNS and persistence with simulated offline discovery on the RG34XX-SP. [USB ADB results](HARDWARE.md#saved-pc-name-recovery)
- [x] Verify the repaired name in the main menu and connection screen through **Tools → Moonlight Test** on the RG34XX-SP. [Handheld results](HARDWARE.md#saved-pc-name-recovery)
- [x] Share the loading layout across connection screens and reserve **M** for NextUI in the frontend. Verify retry, cancellation, and input filtering with the H700 fixture. [Fixture results](HARDWARE.md#connection-screen-and-menu-controls)
- [x] Verify the loading screen, brightness chord, and stream shortcuts through **Tools → Moonlight Test** on the RG34XX-SP. [Handheld results](HARDWARE.md#connection-screen-and-menu-controls)
- [x] Add global pointer and click choices for Mouse Mode. Verify routing in ARM64 SDL and dedicated-reader fixtures. [Fixture results](HARDWARE.md#mouse-mode-controls)
- [x] Exercise Mouse Mode through **Tools → Moonlight Test** on the RG34XX-SP with both controller readers. [Handheld results](HARDWARE.md#mouse-mode-controls)
- [ ] Gather Mouse Mode reports from one-stick and stickless H700 models.

## Phase 6 packaging and reliability

- [x] Install and update **Moonlight Test** alongside Moonlight Next from the shared build. Verify both test executables and the isolated test profile over USB ADB. [Test workflow](BUILD.md#handheld-testing-workflow)
- [x] Open **Moonlight Test** from Tools, pair its separate test client, and verify that a fresh process can list the host's apps.
- [x] Verify a stream and clean session teardown from **Moonlight Test**. [Hardware results](HARDWARE.md#nextui-paths)
- [x] Reproduce SDL audio backlog on the handheld and verify a bounded playback queue with paced and burst delivery. [Audio bench results](BENCHMARKS.md#sdl-audio-playback-queue-recovery)
- [x] Test audio and video sync through a live Wi-Fi dropout and recovery. The stream recovered in sync in the reported run. [Live and bench results](BENCHMARKS.md#sdl-audio-playback-queue-recovery)
- [x] Verify the RG34XX-SP can negotiate 1,024 samples and reduce its pending SDL audio queue in a paced offline test. [Playback period comparison](BENCHMARKS.md#comparing-playback-periods-on-the-rg34xx-sp)
- [x] Compare the 4,096- and 1,024-sample periods by listening and reading live SDL/ALSA logs on the RG34XX-SP. [Live comparison](BENCHMARKS.md#live-playback-period-comparison)
- [x] Integrate lid detection and handoff to the installed NextUI suspend helper after stream teardown. [Lid behavior](UI.md#lid-close-during-streaming)
- [x] Verify a physical lid close, wake to the app list, and a fresh stream after wake with regular input scheduling. The handheld suspended and resumed, Windows cleared the original Desktop session, and picture, sound, and controls worked after reconnecting. [Live lid and wake results](BENCHMARKS.md#rg34xx-sp-lid-close-and-wake)
- [x] Verify the automatic retry screen after waking from Steam Big Picture. Apps reopened and a fresh stream worked. [Big Picture lid and wake results](BENCHMARKS.md#rg34xx-sp-lid-close-and-wake)
- [x] Route a short **Power** press through the lid-close teardown and verify release handling, the stream exit, and the frontend suspend handoff with fixtures.
- [x] Verify **Power** suspend, wake, Desktop cleanup, and app-list recovery in **Moonlight Test**. [Hardware results](HARDWARE.md#power-button-suspend-and-wake)
- [x] Verify global **Resume** automatically reopens Steam Big Picture after **Power** suspend and wake. [Hardware results](HARDWARE.md#power-button-suspend-and-wake)
- [x] Verify the PC's **End** override closes the same app and returns to the app list after wake. [Hardware results](HARDWARE.md#power-button-suspend-and-wake)
- [x] Verify **End** returns directly to the existing Apps list on wake without a connection screen. [Hardware results](HARDWARE.md#power-button-suspend-and-wake)
- [x] Verify the keyboard draft sends text and shortcut groups in order and cancels without sending on both H700 controller readers. [Hardware results](HARDWARE.md#live-stream-overlay)
- [x] Verify the updated **M + L1** keyboard chord with SDL and evdev fixtures and install it in the regular **0.3.0** Pak. [Hardware results](HARDWARE.md#nextui-paths)
- [x] Promote the validated Moonlight Test batch as Moonlight Next **0.3.0**. [Hardware results](HARDWARE.md#nextui-paths)
- [ ] Smoke-test the regular **0.3.0** Pak from Tools through a live stream, including **M + L1**, and return to NextUI. [Testing workflow](BUILD.md#handheld-testing-workflow)
- [x] Verify the **0.3.2** keyboard panel and repeated text in Moonlight Test, and exercise **Finish shortcut** and **Y** through the controller fixtures. [Hardware results](HARDWARE.md#live-stream-overlay)
- [x] Publish **0.3.2** with the Pak Store ZIP and corresponding source, and verify the regular Pak update. [Release](https://github.com/Josu64/moonlight-next/releases/tag/v0.3.2) · [Hardware results](HARDWARE.md#nextui-paths)
- [x] Verify that a live Wi-Fi dropout reaches the retry screen and that Apps opens automatically when the paired endpoint responds again. The endpoint recovered after restarting Vibepollo. [Live Wi-Fi recovery results](BENCHMARKS.md#wi-fi-dropout-and-app-list-recovery)
- [ ] Verify app-list recovery after a full Wi-Fi dropout without restarting the host. The December 5 pass reproduced a stall on Vibepollo's paired HTTPS endpoint. [Live Wi-Fi recovery results](BENCHMARKS.md#wi-fi-dropout-and-app-list-recovery)
- [x] Run the input-before-render comparison in reverse order. Dispatch p95 improved by 31.23 ms with similar pacing during the taps. [Benchmark results](BENCHMARKS.md#input-before-render-comparison)
- [x] Compare sustained gameplay with both input modes and install the per-PC opt-in. The tester preferred input-before-render. Windows virtual display recovery occurred in both modes. [Gameplay follow-up](BENCHMARKS.md#sustained-gameplay-follow-up)
- [x] Recover Cedar resources after three forced decoder exits and verify a fresh decode on the same handheld. [Abrupt exit results](BENCHMARKS.md#cedar-abrupt-process-exit)
- [x] Build a clean-install FFmpeg archive and verify its dependencies and empty-profile startup on the handheld. [Local install archive](BUILD.md#local-install-archive)
- [x] Force a live Desktop engine exit and verify frontend recovery and reconnection. ION, PCM, and framebuffer recovered immediately. [Live crash results](BENCHMARKS.md#live-desktop-engine-crash)
- [x] Verify codec gain, mixer, and playback resource restoration before reconnecting after a forced exit in 0.0.12. [Live crash results](BENCHMARKS.md#live-desktop-engine-crash)
- [x] Validate picture, sound, controller input, and clean shutdown from the FFmpeg install archive. [Live archive results](BENCHMARKS.md#install-archive-streaming)
- [x] Verify that the 0.0.13 quit chord ends a live Steam Big Picture session, the paired host returns to idle, and audio returns to the PC speakers. [Live quit-chord results](HARDWARE.md#live-steam-big-picture-exit)
- [x] Verify the 0.0.14 overlay during a live stream with continuous video and audio, mouse clicks, keyboard input, and the host returning to idle after **End Session**. [Live overlay results](HARDWARE.md#live-stream-overlay)
- [x] Verify right-stick pointer movement and the R1 and R2 click bindings on Windows in 0.0.15. [Live overlay results](HARDWARE.md#live-stream-overlay)
- [ ] Verify the 0.0.16 menu layout over a live stream and that a single press on **End Session** returns the host to idle.
- [ ] Verify the **M + Start** Guide shortcut on Windows.
- [x] Verify **M + L2** cycles through multiple Windows windows and **M + Select** opens Start during a live stream. The live run used the dedicated evdev reader, and the H700 fixture passed on both readers. [Live shortcut results](HARDWARE.md#live-stream-overlay)
- [x] Suppress the stream menu after **M + Volume Up/Down** and verify the chord and plain **M** tap with simulated SDL and evdev events on the RG34XX-SP.
- [x] Verify actual brightness changes and menu behavior during a live pass in **Moonlight Test** with each input reader.
- [x] Render NextUI volume and brightness indicators over the stream and verify their values, positioning, and timeout with simulated input and pixel readback on the RG34XX-SP.
- [x] Verify the volume and brightness indicators over live video with Stream Stats visible in **Moonlight Test** using the dedicated evdev reader. [Live overlay results](HARDWARE.md#live-stream-overlay)
- [x] Verify Stream Stats placement, formatting, and warning recovery with simulated input and network samples on the RG34XX-SP. [Overlay checks](HARDWARE.md#live-stream-overlay)
- [ ] Verify Stream Stats FPS and RTT updates during a live stream on the RG34XX-SP.
- [ ] Resolve [Cedar redistribution](RESEARCH.md#cedar-redistribution-review) or qualify a separately licensed source build for public hardware decoding. Keep FFmpeg available.
- [x] Prepare and verify the matching source and notices for a potential public release. [Package provenance](RESEARCH.md#phase-6-package-provenance)
- [x] Install Moonlight Next 0.1.0 privately over USB ADB and verify startup, preserved pairing and settings, and app listing after upgrading from Preview 0.0.28. [Release handoff](HANDOFF.md#resume-here)
- [x] Reproduce the last-frame hang with the exit chord during Windows shutdown from Steam Big Picture. The engine waited on the host's HTTPS port after stream teardown. [Live shutdown notes](HARDWARE.md#live-windows-shutdown-from-steam-big-picture)
- [x] Repeat Windows shutdown with the exit chord on the updated Pak. The engine exited about three seconds after the first observed HTTPS connection attempt, and the handheld returned to the saved PC list. [Host shutdown recovery](RESEARCH.md#host-shutdown-recovery)
- [x] Verify all fixed preset and scaling combinations with synthetic video on the RG34XX-SP. [Display check](HARDWARE.md)
- [x] Verify a live 640 × 480 stream decodes at the requested size and shows side bars with **Fit Height** on the RG34XX-SP. [Display check](HARDWARE.md)
- [x] Verify a live 768 × 432 stream decodes at the requested size and shows top and bottom bars with **Fit Width** on the RG34XX-SP. [Display check](HARDWARE.md)
- [x] Verify a live 1280 × 720 stream decodes at the requested size with **Fit Width** on the RG34XX-SP. [Display check](HARDWARE.md)
- [x] Verify frame rate presets, Auto, PC inheritance and launch and resume arguments in the macOS frontend fixture.
- [x] Verify 24, 30, 50 and 60 FPS requests and playback on the RG34XX-SP in Moonlight Test. [Live checks](HARDWARE.md)
- [x] Verify Auto selects 60 FPS on the RG34XX-SP and launches with Cedar in Moonlight Test. [Test steps](BUILD.md#verify-streaming-settings)
- [x] Smoke-test 1x Native and Auto in Moonlight Next v0.3.7 on the RG34XX-SP through return to NextUI. [Regular Pak check](HARDWARE.md)
- [x] Add display-relative stream sizes to global and PC settings and verify launch and resume arguments with simulated displays.
- [x] Verify all three native presets in live Desktop sessions on the RG34XX-SP. [Display check](HARDWARE.md)
- [ ] Check all three native presets on a second H700 handheld with a different display size.
- [ ] Verify the requested virtual-display modes and sustained live performance for the new presets on the RG34XX-SP and other target H700 models. [Streaming settings checks](BUILD.md#verify-streaming-settings)

## Open questions in priority order

1. How much do Cedar's lower CPU demand and the SDL upload path change live power and input-to-photon latency?
2. Can the display layer accept the decoded YUV format and memory layout, and what event proves buffer retirement? Measure physical panel cadence before committing to a pacing strategy.
3. Which decoder and renderer paths sustain the stream target without growing queues? Establish a repeatable software baseline while investigating Cedar.
4. Which built-in button events and ALSA settings should the engine use? Confirm controls, 48 kHz stereo, and audio buffer limits on-device.
5. What conditions reproduce the earlier ~33 FPS host output? The repeat reached 60 FPS from WGC to the handheld. If the slowdown recurs, match the helper's retrieval and publication counters to host sends and handheld receives before restarting either device. See [the streaming benchmarks](BENCHMARKS.md#windows-capture-helper-counters).
6. Does the frontend inherit the installed theme and preserve launcher behavior through pairing, streaming, lid closure, and wake?

Phase 2 delivers a functional stream with telemetry. Phase 3 proves hardware decoding and integrates it. Phases 4–6 cover pacing and latency, native frontend integration, and packaging and reliability.

The [Cedar optimization notes](CEDAR_OPTIMIZATION.md) track deferred presentation experiments and the input-before-render follow-up.
