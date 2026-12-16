# Architecture and feasibility

A native Pak and software streaming baseline are working on the verified AArch64 glibc 2.35 system. The TrimUI Cedar runtime's low-delay H.264 mode delivers the current picture at 720 × 480 and 60 FPS. The development client uses Cedar when the pinned runtime is available and the stream matches that mode. It switches to FFmpeg on Cedar failure and requests a fresh IDR as needed. [Cedar measurements](BENCHMARKS.md#cedar-hardware-decode)

## Initial foundation

Use Moonlight Embedded as the candidate for the first streaming engine. Its session handling, Moonlight Common C integration, and existing FFmpeg and ALSA paths give us a reference baseline before adding an H700 backend. Reuse the existing NextUI Moonlight Pak's host and app selection flows through Apostrophe if its frontend ports cleanly to H700. The existing launcher invokes a platform-provided Moonlight binary, so the adaptation needs an explicit engine entry point and argument-based process invocation. [Moonlight Embedded client](https://github.com/moonlight-stream/moonlight-embedded/blob/33142e58ebd576085a076f4ce24881d20b3c4ef5/src/main.c), [Existing NextUI frontend](https://github.com/richieszemeredi/nextui-moonlight-pak/tree/84ead2e0e3d8c663a35701bebdf2d4fdd1ce5a8c/src)

The Preview frontend hands the display and controls to the foreground engine. The engine owns decoding, presentation, input, audio, and the stream overlay.

Request 720 × 480 at 60 FPS through standard Moonlight negotiation. Start with H.264 8-bit 4:2:0 SDR, 8 Mbps, stereo 48 kHz, and an Xbox-compatible controller. Check the actual mode set by Vibepollo. The on-device framebuffer mode is close to 60 Hz, so measure the panel and log cadence drift before deciding how to handle mismatch.

## Video paths to test

1. Establish correctness with FFmpeg software decode and the firmware's SDL2 renderer. Measure CPU use, dropped frames, and pacing.
2. Use Moonlight TSP's offline decoder tool as a reference for a small H700 H.264 experiment. Identify the runtime, ABI, codec plugin, and all dynamic dependencies. First decode a known 720 × 480 clip and compare visible luma/chroma bytes or checksums with software output.
3. Evaluate direct YUV presentation through the H700 display layer once a correct output surface exists. Verify formats, plane strides, ownership, cache maintenance, and the conditions under which the decoder may reuse a buffer. Keep the SDL2 path available for debugging. [Moonlight TSP decoder experiment](https://github.com/isalin/moonlight-tsp/blob/b36a39c18cc36347e417c5df3f04875f4d9652c8/tools/tsp-videotest.c)

Adopt a hardware backend only after it passes correctness, cleanup, and repeated-start tests. Retain the latest presentable frame when behind and keep all compressed frame dependency and buffer-lifetime rules intact. Compare synchronized and immediate presentation with identical input.

The live Cedar path copies out of each NV12 picture before returning it to Cedar. The SDL queue owns the converted 8-bit YUV420 frame through libavutil references. This keeps the decoder's ION buffers off the rendering thread and lets the existing YUV upload path serve both decoders.

## Streaming settings

The host list offers **Settings** even with zero saved PCs. The contextual **X · Customize** action on a saved PC opens **PC Settings**. Each settings session owns a draft shared by its submenus. **Start** from any settings screen commits the draft and returns to PC selection. **B** from a submenu keeps its draft edits and goes back to its parent. **B** at the top level discards the draft. Submenus pass their draft changes and save intent to the parent editor, which persists changed fields and keeps the draft available if a write fails. [Settings controls](UI.md#streaming-settings) · [Frontend](../src/frontend.c)

### Precedence and resets

For each setting, `resolve_stream_settings` uses the first applicable value in this order.

1. An explicit value for the selected PC.
2. An explicit value from global **Settings**.
3. The factory value in the settings definitions.

**Default** in **PC Settings** removes the override for that field. An explicit choice stays pinned even when it equals the current global value. For example, a PC explicitly set to 8 Mbps keeps 8 Mbps when the global value changes to 12 Mbps. A PC using **Default** picks up 12 Mbps when the frontend opens its app list for the next stream. The frontend resolves the profile there and passes concrete values to `engine.sh`. Factory values include 8,000 kbps, Auto (Cedar), 1x Native, and Stretch. VSync, NV12, input before render, and the dedicated reader default to Off. [Settings definitions and resolver](../src/frontend-hosts.c) · [Engine launcher](../phase5/engine.sh)

**Restore defaults** in **PC Settings** stages removal of every override for that PC. In global **Settings**, it stages removal of the saved global values so the factory defaults apply. Edits made after a global reset can be saved together with the reset. Explicit PC choices take precedence over the restored global defaults. [Frontend](../src/frontend.c)

**Controller layout** is global-only. The `controller_layout` key uses `0` for the factory **ABXY** layout and `1` for **BAYX**. The frontend passes the resolved choice to `engine.sh`, which exports `MOONLIGHT_CONTROLLER_LAYOUT` for the stream process. [Settings definitions](../src/frontend-hosts.c) · [Engine launcher](../phase5/engine.sh)

**Stream resolution** sets the Moonlight request and texture size. The fixed presets retain stored IDs 0–3. IDs 4–6 store the 1x, 0.75x, and 0.5x multipliers. The frontend reads the fullscreen SDL renderer output when displaying the options and again before closing the UI for launch or resume. It falls back to Apostrophe’s screen dimensions if the renderer query fails. Each scaled dimension rounds down to an even pixel count for 4:2:0 video.

**Stream frame rate** stores a choice index in `fps`. Indices 0 through 4 represent Auto, 60, 50, 30 and 24 FPS respectively. Missing values default to 60 FPS after inheritance. Auto reads `SDL_GetCurrentDisplayMode(0)` before the UI closes, using the reported integer refresh rate from 24 to 60 Hz and 60 otherwise. The frontend passes the resolved rate as argument 16 to `engine.sh` for launch and resume. Older callers that omit it retain 60 FPS. The headless settings check reports Auto without opening SDL. Older Paks reject profiles with the new key.

**Scaling mode** sets the video rectangle from the SDL renderer's output size. The Pak uses desktop fullscreen, and the same rectangle is used for normal frames and overlay redraws. Fit modes keep the image centered, with a black background for bars and clipping at the output edges for crops. The overlay uses the entire renderer output. [Engine launcher](../phase5/engine.sh) · [SDL presentation patch](../baseline/video-scaling.patch)

**Audio period** requests the number of samples per SDL playback period. `audio_period=0` is the factory choice of 4,096 samples, and `audio_period=1` requests 1,024 samples. The engine uses the standard software queue limit with the shorter period. The startup log reports the negotiated period. [Engine launcher](../phase5/engine.sh) · [SDL audio patch](../baseline/audio-queue-recovery.patch)

**Session on sleep** uses `session_on_sleep=0` for **Resume** (the factory value) and `session_on_sleep=1` for **End**. The frontend passes the resolved value to `engine.sh`, which sets `MOONLIGHT_END_SESSION_ON_SLEEP` for both power and lid exits. **End** uses the existing bounded host cancellation after transport teardown. On wake, the frontend keeps the existing app catalog and selection. With **Resume**, the frontend reconnects through the app catalog and starts the engine in resume-only mode. The engine checks the selected app ID against the host's active app ID before starting the stream. An unavailable session returns to the app catalog. [Settings definitions](../src/frontend-hosts.c) · [Frontend](../src/frontend.c) · [Engine integration](../baseline/power-suspend.patch)

The in-stream **Stream Stats** strip samples the existing received and presented video counters and network RTT once per second when enabled. **Unstable** follows Moonlight Common C's frame-loss warning and also appears after three consecutive samples with at least 20 ms of RTT variation. It clears three seconds after the last qualifying sample. The strip hides while the stream menu is open. Textures are cached and drawn on the renderer thread outside the controller input lock. [Engine integration](../baseline/stream-stats.patch) · [Stream overlay](../baseline/stream-overlay.c)

The in-stream keyboard keeps a draft in overlay state. **Send** queues text spans as UTF-8 and shortcuts as virtual-key events through Moonlight Common C. Text packets split before a repeated character so Windows hosts that send every Unicode key-down in a packet before sending key-ups can release it between presses. Each shortcut presses its modifiers once and releases them after the last key. Editing and canceling a draft send no keyboard input. Both H700 readers use the same overlay navigation and local face-button mapping. [Stream overlay](../baseline/stream-overlay.c) · [Input routing](../baseline/stream-overlay.patch)

### Userdata and migration

The launcher sets `MOONLIGHT_HOSTS` to `$USERDATA_PATH/Moonlight/hosts.tsv`. The client identity and certificates live in `$USERDATA_PATH/Moonlight/keys`, which is managed separately. Hosts are matched by case-insensitive address and port. The save path locks `hosts.tsv.lock`, reloads the file, and applies the update before writing and renaming a temporary file. [Launcher](../phase5/launch.sh) · [Host persistence](../src/frontend-hosts.c)

The in-stream **Mouse Speed** preference lives in `$USERDATA_PATH/Moonlight/mouse-speed` and applies to every PC. The engine loads it at stream startup and defaults to **Medium** if the file is missing or invalid. It replaces the preference atomically after a menu change, outside the controller input lock. Both controller input paths use the same pointer scaling. [Stream overlay](../baseline/stream-overlay.c) · [Engine integration](../baseline/controller-reader.patch)

**Settings → Mouse Mode** stores pointer source, click pair, and click swapping in `$USERDATA_PATH/Moonlight/mouse-controls`. The frontend saves that file atomically, and the engine reads it at stream startup. A missing or invalid file uses the default right stick and R1/R2 mapping. Both input readers use the same mouse controls before gameplay button remapping. The stream menu and mode changes use the existing controller neutralization path to release held clicks and wait for fresh input. [Mouse controls](../baseline/mouse-controls.h) · [Input routing](../baseline/mouse-controls.patch)

A current file has an `@settings-v1` row for global values and an `overrides-v1` field on each saved PC row. Tab-separated `key=value` fields hold the explicit values. A missing field inherits from the next level. A bare marker represents an empty set of saved values. Bitrate is stored in kbps and the other settings use numeric choice indices. Older versions reject files with settings keys introduced after that version. This example sets a global bitrate of 12 Mbps, a 4 Mbps override for one PC, and full inheritance for the other PC.

```tsv
@settings-v1	bitrate=12000
192.0.2.10	47989	First PC	overrides-v1	bitrate=4000
192.0.2.20	47989	Second PC	overrides-v1
```

Version 0.0.22 introduced this format. Host rows from older builds still load, with their address, port, and label retained. Their old positional streaming values are discarded by design and those PCs inherit the global settings. Existing client keys are reused. The next save writes the current format. Version 0.0.23 added the bulk reset controls using the same format. The pre-0.0.22 reader rejects the versioned rows once the file has been rewritten. [Host parser and writer](../src/frontend-hosts.c)

### Adding a setting

Add the enum entry and its definition in the frontend host module. Give the definition a stable storage key, UI label, choices, and factory value. The shared editor puts new choice settings on both screens and adds **Default** to the PC choices. Set `global_only` to omit a setting from **PC Settings** and resolve it solely from the global or factory value. Fields missing from previously saved files follow the same precedence. Keep existing keys and choice indices stable because the on-disk format stores those values. When a setting affects streaming, wire its resolved value through the frontend and engine adapter and check the resulting engine request. [Setting IDs](../src/frontend-hosts.h) · [Definitions and validation](../src/frontend-hosts.c) · [Engine launcher](../phase5/engine.sh) · [Verification steps](BUILD.md#verify-streaming-settings)

## Dedicated H700 controller reader

The Moonlight Next frontend resolves the dedicated reader from the PC override, global default, or factory default of off. It passes the result to the engine as `MOONLIGHT_DEDICATED_READER`. The development stream helper accepts the same environment variable for tests. [Profile persistence](../src/frontend-hosts.c) · [Engine launcher](../phase5/engine.sh) · [Development stream helper](../scripts/baseline-device.sh)

Moonlight shows the option and honors its saved value when NextUI reports `DEVICE=rg34xxsp` or the Pak launcher finds the experimental marker in userdata. Other models use SDL by default, and saving or resetting visible settings preserves any hidden reader preference. [ADB override](BUILD.md#test-the-dedicated-reader-on-other-h700-models)

The reader checks the installed SDL mapping and matches the built-in `ANBERNIC-keys` evdev device by name, IDs, and supported controls. It opens the matching device read-only and polls it on a worker thread. The mapping translates raw H700 controls to the same SDL button and axis values used by NextUI. The physical **A** arrives as `BTN_SOUTH` (304) and translates to SDL **B**. Trigger keys are converted to trigger axes. Treat the mapping table as part of the supported device layout when porting to other hardware. [Reader source](../baseline/controller-reader.c) · [Verified input hardware](HARDWARE.md) · [Pinned NextUI H700 input codes](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/workspace/h700/platform/platform.h#L59-L106)

The engine routes evdev events through the existing controller handlers for the menu, mouse mode, quit chord, and gameplay. While the worker owns the built-in pad, the engine filters that pad's duplicate SDL button and axis events. External controllers use SDL. The worker submits gameplay changes to Moonlight Common C directly. The shared input lock protects controller and overlay state, and `SDL_RenderPresent` runs outside that lock. A custom SDL event wakes the main thread for menu, quit, or device-loss handling. [Engine integration](../baseline/controller-reader.patch)

After local input handling, the shared gameplay path applies the global layout to the built-in pad. Nintendo mode swaps outgoing A/B and X/Y flags for both presses and releases. The engine uses the same mapping for the supported button flags it reports on controller arrival. Physical **A** sends host **A** in Nintendo mode and host **B** in Xbox mode. Both sources keep the same SDL values for the local overlay and latency trace, and the engine reports the same controller type in both layouts. [Engine integration](../baseline/controller-reader.patch)

The reader resynchronizes held controls after an evdev event-queue overrun (`SYN_DROPPED`). Stream teardown wakes and joins the worker and releases held controller and mouse state. If the device stops responding during a session, the main thread discards queued SDL copies for that pad and resumes SDL input while suppressing controls already held at the handoff.

NextUI's `keymon` adjusts brightness for **M + Volume Up/Down**. Moonlight uses the built-in pad's raw SDL joystick volume buttons or their evdev key codes to mark **M** as used. Both input paths share the same chord state and keep the volume buttons local. [Brightness chord handling](../baseline/brightness-chord.patch)

The stream renderer composes the volume and brightness indicators using the installed NextUI icon sheet and palette. It maps the versioned H700 settings area read-only and samples the level only while an indicator is visible. NextUI still applies settings through `keymon`. The regular NextUI indicator draws to its application's SDL surface, so Moonlight composes the indicator in the existing stream renderer. [NextUI settings layout](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/workspace/h700/libmsettings/msettings.c#L19-L62) · [Native indicator rendering](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/workspace/all/common/api.c#L2142-L2218)

The reader supplies the evdev monotonic timestamp to the latency trace for each measured press. The interval from `kernel_us` to `input_us` ends when Moonlight accepts the submission into its input queue. The matching video marker provides a separate measurement through SDL present return. [Trace source](../baseline/latency-trace.c) · [50-tap benchmark](BENCHMARKS.md#dedicated-controller-reader-comparison)

## Power-button suspend

The RG34XX-SP stream loop reads the `axp2202-pek` evdev device alongside the lid check, independently of the selected gameplay reader. It accepts a release following an observed press shorter than one second. The engine reuses lid-close teardown and reports a separate exit status so the frontend can run the installed NextUI suspend helper while the lid is open. [Power input reader](../baseline/controller-reader.c) · [Stream teardown](../baseline/power-suspend.patch)
