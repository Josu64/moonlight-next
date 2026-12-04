# Architecture and feasibility

A native Pak and software streaming baseline are working on the verified AArch64 glibc 2.35 system. The TrimUI Cedar runtime's low-delay H.264 mode delivers the current picture at 720 × 480 and 60 FPS. The development client uses Cedar when the pinned runtime is available and the stream matches that mode. It switches to FFmpeg on Cedar failure and requests a fresh IDR as needed. [Cedar measurements](BENCHMARKS.md#cedar-hardware-decode)

## Initial foundation

Use Moonlight Embedded as the candidate for the first streaming engine. Its session handling, Moonlight Common C integration, and existing FFmpeg and ALSA paths give us a reference baseline before adding an H700 backend. Reuse the existing NextUI Moonlight Pak's host and app selection flows through Apostrophe if its frontend ports cleanly to H700. The existing launcher invokes a platform-provided Moonlight binary, so the adaptation needs an explicit engine entry point and argument-based process invocation. [Moonlight Embedded client](https://github.com/moonlight-stream/moonlight-embedded/blob/33142e58ebd576085a076f4ce24881d20b3c4ef5/src/main.c), [Existing NextUI frontend](https://github.com/richieszemeredi/nextui-moonlight-pak/tree/84ead2e0e3d8c663a35701bebdf2d4fdd1ce5a8c/src)

Keep frontend and engine responsibilities distinct. A frontend can launch the foreground engine and hand it the display and controls. Keep decode, presentation, input, and audio inside the engine. Defer an in-stream menu and any process supervision beyond what is needed to restore the launcher until the baseline runs.

Request 720 × 480 at 60 FPS through standard Moonlight negotiation. Start with H.264 8-bit 4:2:0 SDR, 8 Mbps, stereo 48 kHz, and an Xbox-compatible controller. Check the actual mode set by Vibepollo. The on-device framebuffer mode is close to 60 Hz, so measure the panel and log cadence drift before deciding how to handle mismatch.

## Video paths to test

1. Establish correctness with FFmpeg software decode and the firmware's SDL2 renderer. Measure CPU use, dropped frames, and pacing.
2. Use Moonlight TSP's offline decoder tool as a reference for a small H700 H.264 experiment. Identify the runtime, ABI, codec plugin, and all dynamic dependencies. First decode a known 720 × 480 clip and compare visible luma/chroma bytes or checksums with software output.
3. Evaluate direct YUV presentation through the H700 display layer once a correct output surface exists. Verify formats, plane strides, ownership, cache maintenance, and the conditions under which the decoder may reuse a buffer. Keep the SDL2 path available for debugging. [Moonlight TSP decoder experiment](https://github.com/isalin/moonlight-tsp/blob/b36a39c18cc36347e417c5df3f04875f4d9652c8/tools/tsp-videotest.c)

Adopt a hardware backend only after it passes correctness, cleanup, and repeated-start tests. Retain the latest presentable frame when behind and keep all compressed frame dependency and buffer-lifetime rules intact. Compare synchronized and immediate presentation with identical input.

The live Cedar path copies out of each NV12 picture before returning it to Cedar. The SDL queue owns the converted 8-bit YUV420 frame through libavutil references. This keeps the decoder's ION buffers off the rendering thread and lets the existing YUV upload path serve both decoders.
