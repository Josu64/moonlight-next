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

The frontend reads global defaults and sparse PC overrides from `hosts.tsv`. It resolves each effective value from the PC override, global default, then factory default. Both settings screens use the same definitions. Set a definition’s `global_only` flag to exclude it from PC settings and always resolve it from the global or factory value. [Settings definitions and persistence](../src/frontend-hosts.c)

## Dedicated H700 controller reader

The Preview frontend resolves the dedicated reader from the PC override, global default, or factory default of off. It passes the result to the engine as `MOONLIGHT_DEDICATED_READER`. The development stream helper accepts the same environment variable for tests. [Profile persistence](../src/frontend-hosts.c) · [Preview engine launcher](../phase5/engine.sh) · [Development stream helper](../scripts/baseline-device.sh)

The reader checks the installed SDL mapping and matches the built-in `ANBERNIC-keys` evdev device by name, IDs, and supported controls. It opens the matching device read-only and polls it on a worker thread. The mapping translates raw H700 controls to the same SDL button and axis values used by NextUI. The physical **A** arrives as `BTN_SOUTH` (304) and retains its SDL **B** and Windows **XInput B** mapping. Trigger keys are converted to trigger axes. Treat the mapping table as part of the supported device layout when porting to other hardware. [Reader source](../baseline/controller-reader.c) · [Verified input hardware](HARDWARE.md) · [Pinned NextUI H700 input codes](https://github.com/LoveRetro/NextUI/blob/39a06deadfdd2bd08209208ff40752c8e51a449d/workspace/h700/platform/platform.h#L59-L106)

The engine routes evdev events through the existing controller handlers for the menu, mouse mode, quit chord, and gameplay. While the worker owns the built-in pad, the engine filters that pad's duplicate SDL button and axis events. External controllers use SDL. The worker submits gameplay changes to Moonlight Common C directly. The shared input lock protects controller and overlay state, and `SDL_RenderPresent` runs outside that lock. A custom SDL event wakes the main thread for menu, quit, or device-loss handling. [Engine integration](../baseline/controller-reader.patch)

The reader resynchronizes held controls after an evdev event-queue overrun (`SYN_DROPPED`). Stream teardown wakes and joins the worker and releases held controller and mouse state. If the device stops responding during a session, the main thread discards queued SDL copies for that pad and resumes SDL input while suppressing controls already held at the handoff.

The reader supplies the evdev monotonic timestamp to the latency trace for each measured press. The interval from `kernel_us` to `input_us` ends when Moonlight accepts the submission into its input queue. The matching video marker provides a separate measurement through SDL present return. [Trace source](../baseline/latency-trace.c) · [50-tap benchmark](BENCHMARKS.md#dedicated-controller-reader-comparison)
