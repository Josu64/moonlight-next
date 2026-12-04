# Cedar presentation optimization

Deferred to Phase 4. Use the current Cedar and SDL path as the development baseline. It sustained about 60 FPS at 720 × 480 in the live test, and the FFmpeg fallback recovered from an injected Cedar failure. [Benchmark evidence](BENCHMARKS.md#cedar-low-delay-output-and-live-streaming)

## Experiments

1. **Measure the frame path.** Time Cedar picture availability, the CPU copy and NV12-to-planar conversion, SDL texture upload, and presentation submission separately. Record median and p95 times, process CPU, and dropped frames.
2. **Try direct NV12 upload.** Verify that the installed Mali SDL renderer accepts NV12 and reproduces the reference image. Compare its CPU cost and frame timing with the current planar upload.
3. **Evaluate direct buffer presentation if upload still dominates.** Check DMA-BUF import, plane layout, synchronization, and when the display retires a buffer. Return each picture to Cedar only after the display finishes using it.

## How to compare

Use the same 720 × 480 H.264 60 FPS workload, Windows playback mode, handheld brightness, and Wi-Fi conditions for each run. Measure physical input-to-photon latency and whole-device power alongside the software counters. The first Cedar and FFmpeg live runs used different browser playback modes, so a matched run is needed to quantify power and thermal benefits. [Measurement methods](BENCHMARKS.md#streaming-and-end-to-end-latency)

## Input before render

`MOONLIGHT_INPUT_BEFORE_RENDER=1` handles up to 16 queued SDL events in order before rendering a ready frame. The first A/B matched 25 taps per mode. Dispatch p95 fell from 43.69 ms to 14.19 ms, and median kernel-input-to-SDL-present-return fell from 85.53 ms to 71.07 ms. Median presentation held near 59.5 FPS. The drop rate in the comparison windows was 0.69% for the control and 0.75% for the variant. Regular scheduling remains the default. [A/B results](BENCHMARKS.md#input-before-render-comparison)

The reverse-order repeat lowered dispatch p95 from 47.17 to 15.94 ms across 25 scored taps per mode, with a median presentation rate of about 59.6 FPS in both passes. The tester preferred the enabled mode in the gameplay comparison. The Windows virtual display disappeared and recovered early in both streams. Moonlight Preview 0.0.11 adds **Input before render** as a per-PC setting, off by default. [Reverse-order results](BENCHMARKS.md#input-before-render-comparison) · [Gameplay follow-up](BENCHMARKS.md#sustained-gameplay-follow-up)
