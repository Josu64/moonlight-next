# NextUI interface

Apostrophe at `5ed3f74abc89c94848afa08b77d416ee544b1571` is the toolkit for Moonlight Next. It uses `nextval.elf`, system fonts, and NextUI settings for theme values, status elements, and button hints. The existing Moonlight Pak informed the host and app screen flow. The frontend uses its own engine adapter and passes host names and app titles as process arguments. [Apostrophe theme implementation](https://github.com/Helaas/Apostrophe/blob/5ed3f74abc89c94848afa08b77d416ee544b1571/include/apostrophe.h), [Existing Moonlight Pak](https://github.com/richieszemeredi/nextui-moonlight-pak/tree/84ead2e0e3d8c663a35701bebdf2d4fdd1ce5a8c), [Shortcuts source](https://github.com/Helaas/nextui-shortcuts-pak/tree/efb711780aa2f6d7dd7113e55b0bae1dc336edd4/src)

The **Moonlight Next** menu shows saved PCs, **Add PC**, and **Settings**. Selecting a PC loads its current app list under **Connecting to PC**, with Desktop focused when available. The connection and pre-stream checks share the centered status message and loading indicator. If the PC is slow to respond, **Waiting for PC…** stays visible as Moonlight retries. Press **B · Back** to return to the saved PC list. Moonlight offers pairing when the host confirms it is required.

If a stream drops, **Stream disconnected** opens the same recovery screen. Apps reopens when the PC responds and keeps the previous selection if that app is still listed. Select an app to start or resume streaming. Moonlight also checks that the PC is available before starting a stream. The B button backs out through the host list to NextUI.

In the menus, **M + Volume Up/Down** adjusts brightness through NextUI. During a stream, **M** opens the stream menu and also serves as a modifier for the stream shortcuts.

The macOS preview rendered the first host and app screens at 720 × 480 with the handheld's theme colors, font, and status assets from a local preview cache. The preview accepted keyboard confirm and back and focused Desktop in the sample app list. The theme export can be supplied to the preview through `AP_NEXTVAL_PATH`. [Frontend build notes](BUILD.md#moonlight-next-frontend)

## Host setup

**Add PC** looks for IPv4 GameStream hosts over mDNS. **Enter address** accepts an IPv4 address or DNS hostname when discovery misses. For an unpaired PC, the handheld shows a PIN while the engine waits for approval on the host. A successful pairing check saves the endpoint to the host list. Saving the same address and port again selects the existing entry. The legacy PC is imported on first launch and uses the same existing client identity. [Vibepollo pairing instructions](https://github.com/Nonary/Vibepollo/blob/c286d08628ea059d013e94c65869e4260576d2d0/docs/getting_started.md#configuration)

The saved PC list shows the PC name when one is available and uses the saved address otherwise. On launch, Moonlight checks the local network in the background for names to replace address-only or legacy **Windows PC** labels. **Add PC** can also update these labels when discovery finds the saved address and port. Moonlight keeps the learned name when the PC goes offline.

The installed H700 build discovered the Windows PC, migrated its saved entry, and listed all four apps. The December 3, 2026 live PIN test paired a fresh temporary identity from the handheld. A fresh frontend process reopened the saved PC and retrieved all four apps. The temporary authorization and test Pak were removed. The normal Moonlight Preview pairing was checked separately afterward.

## Streaming settings

Open **Settings** from the main menu to choose defaults for all PCs. Highlight a saved PC and press **X · Customize** to open **PC Settings**. Every streaming setting on that screen offers **Default**, which follows the current global value for the next stream. A specific choice applies only to that PC. **Start** saves the full draft from any settings screen and returns to PC selection. **B** goes back from a submenu with its changes pending. **B** at the top level discards the whole draft. Newly added PCs start with every setting on **Default**. During the one-time migration from builds before 0.0.22, saved PCs and pairing are carried forward and their streaming settings start at the factory values. [Storage and migration](ARCHITECTURE.md#userdata-and-migration)

Starting in 0.0.23, use **Restore defaults** at the bottom of either screen. In **PC Settings**, it switches every setting for that PC to **Default** so it inherits the global values. In **Settings**, it restores the factory streaming values. Press **Start** to save the reset or **B** at the top level to discard it.

**Stream resolution** sets what Moonlight requests from the PC on the next stream. The default **1x Native** follows the handheld display. **0.75x Native** and **0.5x Native** scale both dimensions. The menu shows the resulting pixel size, rounded down to even dimensions. On a 720 × 480 screen these options request 720 × 480, 540 × 360, and 360 × 240 respectively. On a 640 × 480 screen they request 640 × 480, 480 × 360, and 320 × 240.

The fixed presets are **720 × 480 (3:2)**, **640 × 480 (4:3)**, **768 × 432 (16:9)**, and **1280 × 720 (16:9)**. Existing fixed choices stay fixed. Auto uses FFmpeg for any request other than 720 × 480 at 60 FPS.

**Stream frame rate** requests **60 FPS** by default. Choose **50 FPS**, **30 FPS**, **24 FPS**, or **Auto** globally or for a saved PC. Auto shows the current target and checks the display again before launch and resume. It uses the integer refresh rate reported by SDL from 24 through 60 Hz, falling back to 60 FPS for missing or out-of-range readings. A PC set to **Default** follows the global choice. Changing the request leaves bitrate, VSync and the handheld display mode alone. Stream Stats shows the actual received and presented rates, which can be lower.

**Scaling mode** sets how Moonlight draws the stream on the handheld. **Stretch**, the factory choice, fills the display and can change the picture's proportions. **Fit Width** and **Fit Height** preserve proportions and match the named dimension. Depending on the ratios, the other dimension has centered black bars or a centered crop. On the RG34XX-SP, **Fit Height** shows all of a 4:3 stream and **Fit Width** shows all of a 16:9 stream. You can set or inherit the resolution and scaling mode independently.

**Audio period** controls the playback block size for the next stream. **4096 samples** is the factory setting. **1024 samples (Low latency)** requests a shorter block to reduce playback delay. You can set it globally or override it for a saved PC. [RG34XX-SP audio comparison](BENCHMARKS.md#live-playback-period-comparison)

**Session on sleep** applies when the lid closes or you briefly press **Power** during a stream. Choose **Resume** to keep the host session available and reopen the stream automatically on wake. Choose **End** to close the host session before sleep and go straight back to the existing app list on wake. **Resume** is the factory setting. Each saved PC can follow **Default** or choose its own behavior.

The settings list offers bitrate presets and custom bitrate, VSync, automatic Cedar or forced FFmpeg, **NV12 (Cedar)**, and **Input before render**. **Dedicated controller reader** is available on the RG34XX-SP and carries an **experimental** subtitle. NV12, input before render, and the dedicated reader are off at the factory defaults. NV12 applies when streaming with Cedar and a renderer that supports native NV12. SDL handles external controllers and supplies the built-in controller path if the dedicated reader is unavailable. [NV12 replay measurements](BENCHMARKS.md#cedar-nv12-offline-replay) · [Input scheduling measurements](BENCHMARKS.md#input-before-render-comparison) · [ADB override for other H700 models](BUILD.md#test-the-dedicated-reader-on-other-h700-models)

In global **Settings**, set **Controller layout** to **BAYX** and press **Start** to make the built-in handheld's face buttons send their printed letters to the PC on the next stream. **ABXY** is the factory setting and uses Xbox button positions. The choice applies to all saved PCs, with either reader. Local Moonlight menus and external controllers keep their existing mappings. Steam and games choose their prompts based on the host controller and game settings. [Controller input architecture](ARCHITECTURE.md#dedicated-h700-controller-reader)

In the 0.0.8 preview, a macOS check exercised the settings controls, saved one PC's profile independently of another, then passed the saved settings through the launcher to a test engine and rendered its session report. On December 3, 2026, the tester saved the 4 Mbps preset on the handheld and started Desktop. The engine log confirmed a 720 × 480, 60 FPS H.264 request at 4,000 kbps with Cedar and VSync off. The 29.14-second Desktop run received and presented 946 frames, an average of 32.46 FPS, with zero drops or sequence gaps and a final 1 ms network RTT estimate. The tester saw the summary show Cedar and 4 Mbps after disconnect. A fresh frontend check read the saved 4 Mbps profile and retrieved the app list. The paired host returned to idle.

The version 0.0.11 settings check saved and reloaded **Input before render** and verified the engine arguments for both states. The deployed frontend listed apps with the saved 4 Mbps profile and read the enabled mode from an isolated copy of that profile.

On December 4, 2026, the tester paired the clean Moonlight Settings Test 0.0.22 Pak on the RG34XX-SP running NextUI `NextUI-20261013-0` (`39a06de`). The new client initially needed **Launch applications** permission enabled in Vibepollo's **Client Management**. With the global bitrate at 12 Mbps and the PC on **Default**, the Moonlight Embedded 2.7.1 client logged a request for 720 × 480 at 60 FPS and 12,000 kbps. The tester exited the live Desktop stream and the engine returned status 0. The request and exit status were read over USB ADB. Filtered output is under `build/phase5/global-settings-live/`.

In two follow-up Desktop streams on the same build, the tester set the PC to 4 Mbps and then switched it back to **Default**. The global value stayed at 12 Mbps. The saved PC row contained a 4,000 kbps override in the first pass and inherited bitrate in the second. The engine logged requests for 4,000 and 12,000 kbps respectively, and both streams exited with status 0. Both passes used the dedicated controller reader. The filtered ADB logs are `desktop-override.log` and `desktop-default.log` in the same directory.

## Mouse Mode settings

Open **Settings → Mouse Mode** to set the handheld controls for every PC. Choose **Right stick**, **Left stick**, or **D-pad** for the pointer. A quick D-pad tap moves the pointer a short distance, and holding a direction speeds it up. **Mouse Speed** in the stream menu applies to each pointer option.

**Click buttons** maps **R1 / R2** or physical **Y / X** to left and right click, in that order. **Swap left/right click** reverses the selected pair. The defaults are **Right stick**, **R1 / R2**, and swap **Off**. **Restore defaults** stages the original mouse controls. **Start** saves all pending settings changes and returns to PC selection.

## In-stream menu

Tap **M** to open the menu over live video and audio. The menu shows the streamed app title, the handheld battery percentage, and the clock in the NextUI time format. Use **Up** and **Down** to move through the list. The rows scroll as needed while the title and button prompts stay in place. Press **A** to select or **B** to go back. **Continue** returns to the stream. Selecting **End Session** starts closing the session on the PC immediately.

- **M + Start** sends the controller's Guide button to the PC. Hold **M** first.
- **M + Volume Up/Down** adjusts the handheld brightness. Releasing **M** after that chord leaves the stream menu in its current state.
- **M + L1** opens the keyboard directly. Press **B** to cancel and return to the stream.
- **Volume Up/Down** and **M + Volume Up/Down** show the corresponding NextUI indicator over the video. It stays visible while a volume button is held and clears shortly after release. With **Stream Stats** at the top, the indicator appears below the stats strip.
- **M + L2** opens the Windows app switcher. Hold **M** and tap **L2** once per window you want to move through. Release **M** to select the highlighted window.
- **M + Select** taps the Windows key. Hold **M** first with the stream menu closed.
- **Mouse Mode** shows its current state on the right. Use **Left** or **Right** to change it while the menu is open. Press **A**, **B**, or **M** to return to the stream with that selection. Hold **M** and tap **R1** to toggle Mouse Mode in the stream. The selected stick also provides **M + L3** for the left stick or **M + R3** for the right stick. While a menu is open, the D-pad navigates and mouse input pauses.
- **Mouse Speed** uses **Left** and **Right** to choose **Slow** (25%), **Medium** (55%), or **Fast** (100% of the original speed). **Medium** is the default. The selected speed is shared by all PCs and saved for future streams.
- **Stream Stats** uses **Left** and **Right** to choose **Off**, **Top**, or **Bottom** for the current stream. The strip shows received and presented video FPS, in that order, and the network round-trip estimate. **Unstable** appears when Moonlight detects a poor connection or sustained RTT variation. The strip starts off for each stream.
- **Keyboard** opens a single draft for text and shortcuts. Use the D-pad to select a key and **A** to add it. **Shift text** changes letters and symbols for typing. **X** deletes the last character or shortcut. Press **Start** to send the draft in order and return to the stream. **B** discards the draft and returns to the screen that opened the keyboard.
- To add a shortcut, select **Ctrl**, **Alt**, **Shift**, or **Win**, then add one or more keys. Choose **Finish shortcut** or press **Y** to close that group and keep composing. Pressing **Start** also finishes any shortcut that has keys. For **Ctrl + Alt + H E L L O**, add the two modifiers and the five letters. Moonlight holds both modifiers for all five key taps. Function keys and keys such as **Enter** and **Esc** can also be added on their own.

## End session

In Moonlight Preview 0.0.13, **Start + Select + L1 + R1** disconnects the handheld and requests that the PC end the streamed app's session. After disconnecting, the engine checks the paired host's current app ID before sending the request. If the PC refuses or cannot confirm the request, the frontend shows an error. A resumable host session can be reopened once the PC is reachable.

During a nearly three-hour test, the tester reported that the preview streamed successfully, that audio went out of sync after weak Wi-Fi, and that reconnecting restored sync. The handheld log showed a clean stop, including acknowledgment from the ENet peer. Paired GameStream status still reported a resumable Desktop session. The configured Desktop entry on this host has no launch, preparation, or detached commands.

Moonlight Preview 0.0.6 introduced host termination for Desktop. The H700 event check distinguished the chord from an SDL quit event or timeout. The subsequent live Desktop test logged host confirmation and exit status 0, then reopened Apostrophe. Paired GameStream status reported `currentgame=0` and `SUNSHINE_SERVER_FREE`. Version 0.0.9 also passed a live audio recovery check after a Wi-Fi interruption. [Vibepollo cancel handling](https://github.com/Nonary/Vibepollo/blob/c286d08628ea059d013e94c65869e4260576d2d0/src/nvhttp.cpp#L6706-L6800) · [Audio recovery results](BENCHMARKS.md#sdl-audio-playback-queue-recovery)

## Lid close during streaming

Moonlight watches the RG34XX-SP lid sensor during a stream. Closing the lid stops the transport and releases the local audio, renderer, and decoder. After the engine exits, the frontend calls the installed NextUI suspend helper if the lid is still closed. With **Resume**, **Reconnecting to PC** retries until the PC responds or you press **B · Back**. Moonlight reopens the stream if the same app is still active on the PC. If the session has ended, Moonlight shows the app list. With **End**, Moonlight returns directly to the existing app list and contacts the PC when you select an app again.

The on-device event-loop check detected a simulated lid close during an idle wait. A local frontend check verified that the helper is called for a closed lid and skipped after a quick reopen. In the live test the handheld suspended, woke to the app list, and reconnected with picture, sound, and controller response. [Live lid and wake results](BENCHMARKS.md#rg34xx-sp-lid-close-and-wake)

## Power button during streaming

On the RG34XX-SP, briefly press and release **Power** during a stream to suspend with the lid open. Moonlight applies the same **Session on sleep** choice as lid close. Press **Power** again to wake.
