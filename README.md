# Moonlight Next

A native Moonlight-compatible game-streaming Pak for the Anbernic RG34XX-SP. The initial stream target is 720 × 480 at 60 FPS with H.264 and a Vibepollo-managed virtual display.

Moonlight Next streams at 720 × 480 using Cedar H.264 decode when the local runtime is available, with FFmpeg fallback. The native frontend discovers PCs, pairs over the network, and opens the app lists of saved hosts.

## Run Moonlight Next

On the handheld, open **Tools → Moonlight Next**. Choose a saved PC or use **Add PC** to find one and pair it. Highlight a PC and press **X** for its streaming settings. During a stream, tap **M** to open the menu over live video. Choose **End Session** to end the session on the PC and return to the app list. Use **B** to go back or leave the Pak.

Version 0.1.0 is a private release installed over USB ADB. The [build notes](docs/BUILD.md#moonlight-next-frontend) cover fresh installs, upgrades from Moonlight Preview, and the macOS UI preview.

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
