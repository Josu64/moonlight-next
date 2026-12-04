# Moonlight for NextUI

A native Moonlight-compatible game-streaming Pak for the Anbernic RG34XX-SP. The initial stream target is 720 × 480 at 60 FPS with H.264 and a Vibepollo-managed virtual display.

The RG34XX-SP development client streams at 720 × 480 using Cedar H.264 decode with FFmpeg fallback. The native frontend preview can discover PCs, pair over the network, and open the app lists of saved hosts.

## Run the frontend preview

On the handheld, open **Tools → Moonlight Preview**. Choose a saved PC or use **Add PC** to find one and pair it. Highlight a PC and press **X** for its streaming settings. During a stream, tap **M** to open the menu over live video. Choose **End Session** to end the session on the PC and see the session summary. Use **B** to go back from the app list or leave the Pak.

Development build, install, and preview commands are in the [frontend build notes](docs/BUILD.md#native-frontend-preview). For a clean installation using FFmpeg, use the [local install archive instructions](docs/BUILD.md#local-install-archive).

## Run the device probe

Connect one handheld over a USB data cable, then run:

```sh
make probe
```

The probe reads system, display, input, audio, and library metadata and sends the report to standard output. It can find ADB in the standard macOS Android SDK path. See the [build notes](docs/BUILD.md) for alternate ADB paths and report capture.

## Build and deploy the smoke test

```sh
make doctor
make smoke
make deploy
```

Open **Tools → Moonlight** on the handheld. Run `make logs` to read its launch log.

- [Development plan](DevelopmentPlan.md)
- [Hardware findings](docs/HARDWARE.md) and [upstream research](docs/RESEARCH.md)
- [Architecture](docs/ARCHITECTURE.md) and [UI direction](docs/UI.md)
- [Roadmap](docs/ROADMAP.md) and [benchmark methodology](docs/BENCHMARKS.md)
