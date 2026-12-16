# Moonlight Next

Moonlight Next is a native Moonlight-compatible game-streaming Pak for NextUI on Anbernic H700 handhelds. Development and live streaming tests have focused on the **RG34XX-SP** with **Vibepollo on Windows**. [Download Moonlight Next 0.3.5](https://github.com/Josu64/moonlight-next/releases/tag/v0.3.5)

The development build defaults to **1x Native** (720 × 480 on the RG34XX-SP) at 60 FPS with H.264 video and an 8 Mbps bitrate. The install archive uses FFmpeg. A development install with the local Cedar runtime can use hardware decoding at 720 × 480 and 60 FPS, with FFmpeg fallback. [Hardware and testing notes](docs/HARDWARE.md) · [Build and deployment](docs/BUILD.md)

## Install and pair

1. Download `Moonlight.Next.pak.zip` from the GitHub release. In `Tools/h700/` on your NextUI SD card, create a folder named `Moonlight Next.pak` and extract the ZIP contents into it. `launch.sh` and `pak.json` belong directly inside that folder.
2. On the handheld, open **Tools → Moonlight Next → Add PC**. Choose your streaming PC on the same network or use **Enter address** to enter its IPv4 address or hostname.
3. Enter the PIN shown on the handheld in your streaming host’s pairing page. On Vibepollo, use the **PIN** page and enable **Launch applications** for the paired client in **Client Management** if needed.
4. Select the saved PC and choose an app to start streaming. Press **B** to go back through the menus.

To build the archive locally or install over USB ADB, follow the build notes. They also cover upgrading from Moonlight Preview. [Archive build](docs/BUILD.md#local-install-archive) · [USB installs and upgrades](docs/BUILD.md#moonlight-next-frontend)

## In-stream controls

Tap **M** to open or close the menu over live video. Press **A** to select and **B** to go back. To use a chord, close the menu and hold **M** before pressing the second button.

| Chord | Action |
| --- | --- |
| **M + Start** | Sends the controller’s Guide (Xbox) button to the PC. |
| **M + Select** | Sends the Windows key to open Start. |
| **M + L1** | Opens the keyboard composer. |
| **M + L2** | Opens the Windows app switcher (Alt+Tab). Keep holding **M**, tap **L2** to cycle through windows, then release **M** to select. |
| **M + Volume Up/Down** | Adjusts handheld brightness and shows the NextUI indicator over the stream. |
| **M + R1** | Toggles [Mouse Mode](#mouse-mode) with any pointer setting. |
| **M + L3** or **M + R3** | Toggles Mouse Mode if the matching stick is selected for the pointer. |

The menu also has **Mouse Speed**, a **Keyboard** that drafts text and shortcuts together, and **Stream Stats**, which shows received FPS, presented FPS, and network round-trip time. Choose **End Session** or press **L1 + R1 + Select + Start** to disconnect and ask the PC to end the session. [In-stream menu details](docs/UI.md#in-stream-menu)

On the RG34XX-SP, close the lid or briefly press **Power** to suspend during a stream. **Session on sleep** controls what happens on wake. **Resume** reopens the same session if it’s still active. **End** closes the session before sleep and goes straight back to Apps on wake. [Sleep behavior](docs/UI.md#lid-close-during-streaming)

## Mouse Mode

Open **Settings → Mouse Mode** to choose the controls for all PCs.

| Setting | Choices |
| --- | --- |
| **Pointer** | **Right stick** (default), **Left stick**, or **D-pad**. Tap the D-pad for small movements or hold a direction to move faster. |
| **Click buttons** | **R1 / R2** (default) or the physical **Y / X** buttons. The first button left-clicks and the second right-clicks. |
| **Swap left/right click** | Reverses the selected click pair. Off by default. |

For a handheld without sticks, choose **D-pad** and **Y / X**, then hold **M** and tap **R1** during a stream to toggle Mouse Mode. Adjust pointer speed with **Mouse Speed** in the stream menu. [Mouse Mode details](docs/UI.md#mouse-mode-settings)

## Streaming settings

Open **Settings** from the main menu to set defaults for all PCs. Highlight a saved PC and press **X** to customize it. Select **Default** for any per-PC setting that should follow the global value. Press **Start** from Settings or any submenu to save all pending changes and return to PC selection. Press **B** to go back from a submenu or to discard the draft from the top-level settings screen.

In the development build, **Stream frame rate** offers **60 FPS** (default), **50 FPS**, **30 FPS**, **24 FPS**, and **Auto**. Auto follows the display refresh rate reported by SDL from 24 to 60 Hz and uses 60 FPS otherwise.

In the development build, choose **1x Native**, **0.75x Native**, or **0.5x Native** to follow the handheld display. Fixed sizes remain available at **720 × 480**, **640 × 480**, **768 × 432**, or **1280 × 720**, with **Stretch**, **Fit Width**, or **Fit Height** scaling. You can also tune bitrate, VSync, the decoder, the audio playback period, and input timing. The experimental **Dedicated controller reader** is off by default and appears on the RG34XX-SP. [Streaming settings reference](docs/UI.md#streaming-settings) · [Enable the reader setting on other H700 models](docs/BUILD.md#test-the-dedicated-reader-on-other-h700-models)

## Development

- [Build, package, deploy over USB, and run the macOS UI preview](docs/BUILD.md)
- [Hardware verification](docs/HARDWARE.md) and [benchmarks](docs/BENCHMARKS.md)
- [Architecture](docs/ARCHITECTURE.md) and [roadmap](docs/ROADMAP.md)
- [Upstream projects and package notices](docs/RESEARCH.md#phase-6-package-provenance)

## License

Moonlight Next's own code is licensed under the GNU General Public License, version 3 or later. Bundled software retains its upstream copyright and license terms. [GPLv3 text](LICENSE) · [Upstream modifications and notices](baseline/NOTICE.md)
