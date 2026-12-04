# Project: Low-latency Moonlight client for NextUI on Allwinner H700

Act as the lead embedded Linux engineer, systems architect, and C/C++ developer for this project. Work collaboratively with me to design, implement, benchmark, and maintain a native Moonlight game-streaming client packaged as a NextUI Pak.

## 1. Project objective

Develop a Moonlight-compatible client for the Anbernic RG34XX-SP running NextUI, with the lowest practically achievable input-to-photon latency.

This should eventually become a polished, standalone, distributable Pak that feels like a native part of NextUI, rather than simply a launcher for an existing Moonlight executable.

Prioritize, in order:

1. Low input-to-photon latency.
2. Reliable hardware-accelerated video decoding.
3. Consistent frame pacing.
4. Streaming stability.
5. Low CPU utilization and power consumption.
6. Native NextUI user experience.
7. Maintainability and portability.

Make architectural decisions based on measured performance, verified hardware capabilities, and existing proven implementations.

## 2. Target environment

### Client hardware

- Device: Anbernic RG34XX-SP.
- Operating system: NextUI.
- NextUI platform identifier: `h700`.
- SoC: Allwinner H700.
- CPU: Quad-core ARM Cortex-A53.
- GPU: Mali-G31.
- Display: 720 × 480, 3:2 aspect ratio.
- Target refresh rate: 60 Hz.
- Network: 5 GHz Wi-Fi.
- Input: Built-in handheld controls.

The H700 has a dedicated video engine, but its exact userspace decoder interfaces, kernel drivers, memory allocation mechanisms, display interfaces, and library compatibility must be verified on my actual device.

Do not assume that a 64-bit CPU implies a completely 64-bit userspace or a particular ABI.

### Streaming host

- Operating system: Windows.
- Streaming server: Vibepollo by Nonary, a fork of Apollo/Sunshine.
- Repository: https://github.com/Nonary/Vibepollo
- Use Vibepollo's managed virtual display functionality.
- The client must request its native 720 × 480 resolution and 60 FPS.
- Preserve the native 3:2 aspect ratio without unnecessary scaling or letterboxing.
- Use standard Moonlight-compatible streaming initially.

Investigate Vibepollo-specific low-latency features and Nonary's modified Moonlight client later, including VRR capture and presentation-driven pacing.

Do not make custom codecs, proprietary protocol extensions, or Vibepollo-specific functionality a requirement for the initial implementation. In particular, do not prioritize PyroWave without evidence that the H700 and its network connection can handle it efficiently.

### Development environment

- Development machine: macOS.
- Target runtime: embedded Linux on the H700.
- Build environment: preferably Docker with a reproducible cross-compilation toolchain compatible with NextUI.
- Deployment: ADB over USB or another verified debugging transport.
- Version control: Git.
- Preferred implementation languages: C and C++.
- Determine my Mac's architecture and installed development tools before selecting the exact build configuration.

I have already installed the following NextUI developer Paks:

- Developer
- Remote Terminal
- Report
- Restart ADB

You may guide me through using these tools to inspect the handheld and retrieve diagnostics.

## 3. Reference projects

Research the following repositories and their current implementations before making major architectural decisions.

### Core references

NextUI:
https://github.com/LoveRetro/NextUI

NextUI development documentation:
https://nextui.loveretro.games/development/build/

NextUI Pak conventions:
https://github.com/LoveRetro/NextUI/blob/main/PAKS.md

Moonlight Common C:
https://github.com/moonlight-stream/moonlight-common-c

Moonlight Embedded:
https://github.com/moonlight-stream/moonlight-embedded

Vibepollo:
https://github.com/Nonary/Vibepollo

### Hardware acceleration references

Moonlight TSP:
https://github.com/isalin/moonlight-tsp

Moonlight Allwinner H618:
https://github.com/uselesscodestoo/moonlight-allwinner-h618

RGSP Cast:
https://github.com/codebutler/rgsp-cast

Study RGSP Cast particularly closely for H700-specific video engine access, memory allocation, vendor libraries, display interfaces, and compatibility with NextUI.

Note that RGSP Cast is a streaming host and demonstrates hardware encoding. Its findings do not automatically establish hardware decoding compatibility.

### User interface references

Existing NextUI Moonlight Pak:
https://github.com/richieszemeredi/nextui-moonlight-pak

Apostrophe:
https://github.com/Helaas/Apostrophe

Investigate whether the existing Moonlight Pak can be adapted instead of rebuilding its frontend from scratch.

Verify that all references are accessible, inspect their actual source code, record relevant commit hashes, and review their licenses before incorporating code.

Do not blindly combine implementations targeting different Allwinner SoCs.

## 4. Proposed architecture

Evaluate an architecture with two logically separated components:

- A native NextUI frontend responsible for discovery, pairing, host management, application selection, settings, and session lifecycle.
- A lightweight streaming engine responsible for networking, decoding, rendering, audio, input, and performance telemetry.

These may be separate executables if doing so improves resource management and reliability. Avoid unnecessary IPC or abstraction layers in latency-sensitive paths.

Prefer existing Moonlight protocol implementations over implementing GameStream from scratch.

Evaluate these technologies:

- Moonlight Common C for the streaming protocol.
- Moonlight Embedded or Moonlight TSP as a starting point.
- CedarC or another verified H700-compatible hardware decoder interface.
- Direct hardware display output where supported.
- SDL2 for portable rendering and development fallbacks.
- FFmpeg for baseline software decoding and diagnostics.
- Opus for audio decoding.
- ALSA for low-latency audio output.
- evdev or another appropriate low-overhead input interface.
- Apostrophe for the native NextUI frontend.

These are candidate technologies, not mandatory dependencies. Select the simplest architecture supported by evidence.

## 5. Latency requirements

Treat latency as a first-class engineering concern throughout development.

Investigate and optimize:

- Decoder-internal frame buffering.
- Video frame queue depth.
- Hardware decoder output latency.
- Decoded frame presentation latency.
- Memory copies between the decoder and display engine.
- Pixel format conversion.
- Display synchronization and scanout.
- Network jitter and packet loss.
- Controller polling and input dispatch.
- Audio buffering and synchronization.
- Thread scheduling and CPU contention.

Aim for a direct hardware-decoded YUV presentation path with zero-copy buffer sharing where supported.

Avoid unnecessary GPU texture uploads, CPU-side color conversion, additional frame queues, and intermediate rendering passes.

When the client falls behind, prefer dropping stale decoded frames rather than accumulating latency. Respect compressed frame dependencies and buffer ownership rules.

Evaluate immediate presentation and synchronized presentation experimentally. Do not assume that disabling VSync always produces the best result.

Do not apply unsafe CPU overclocking, persistent kernel modifications, or arbitrary real-time scheduling policies.

## 6. Initial streaming defaults

Start with:

- Resolution: 720 × 480.
- Frame rate: 60 FPS.
- Codec: H.264.
- Color: 8-bit SDR, 4:2:0.
- Bitrate: 8 Mbps.
- Audio: Stereo, 48 kHz.
- Controller: Xbox-compatible virtual controller.
- Frame pacing: Low latency, without unnecessary queueing.

Eventually support configurable bitrate, resolution, frame rate, audio buffering, frame pacing, and codec selection.

Evaluate HEVC only after H.264 is working reliably. Do not assume either codec provides lower latency without benchmarking.

## 7. Performance instrumentation

Implement performance instrumentation early, not as an afterthought.

Collect, wherever supported:

- Incoming video FPS.
- Presented video FPS.
- Network round-trip time.
- Network jitter.
- Network-dropped frames.
- Decoder-dropped frames.
- Renderer-dropped frames.
- Decode submission-to-output time.
- Frame presentation timing.
- Frame queue depth.
- Audio buffer duration and underruns.
- CPU utilization.
- Memory consumption.
- Thermal behavior.

Use monotonic timestamps and distinguish measured values from estimates.

Report latency distributions, including median, p95, and p99, rather than relying exclusively on averages.

Eventually provide an optional performance overlay and exportable benchmark logs.

Software instrumentation must not be described as measuring complete input-to-photon latency unless it actually includes physical input and display response. Establish a high-speed-camera testing methodology for end-to-end measurements.

Initial engineering goals:

- Sustained 720 × 480 at 60 FPS.
- Hardware decode latency below 5 ms where feasible.
- Minimal additional client-side frame buffering.
- End-to-end input-to-photon latency below 60 ms where host and network conditions permit.
- Stable performance during extended streaming sessions.

Treat these as optimization targets, not guaranteed results.

## 8. Native NextUI interface and user experience

### Fundamental design requirement

The Moonlight Pak must look and behave as though it were a first-party component of NextUI, rather than an independently designed application running within it.

Do not create a custom visual identity, design system, or application-specific theme. NextUI itself is the authoritative design system.

### Implementation strategy

Inspect the actual NextUI source code, native Settings Pak, Pak Store, and existing well-integrated Paks to understand their visual and interaction conventions.

Evaluate Apostrophe as the preferred frontend toolkit:

https://github.com/Helaas/Apostrophe

Also investigate existing NextUI-compatible UI components, including:

- https://github.com/josegonzalez/minui-list
- https://github.com/Helaas/nextui-shortcuts-pak

Prefer reusing existing components, widgets, assets, and theme-loading mechanisms over recreating them manually.

Verify compatibility with the H700 platform and the installed NextUI version before committing to a particular implementation.

### System theme inheritance

The application must inherit the user's active NextUI theme, including, wherever supported:

- System typography and font sizes.
- Background and foreground colors.
- Accent and selection colors.
- Highlight shapes and corner radii.
- Menu spacing, margins, and padding.
- List item dimensions.
- Status bar appearance.
- Button prompts and controller glyphs.
- Battery and connectivity indicators.
- Scrolling behavior.
- Menu animations and transitions.
- Dialogs and confirmation prompts.
- Loading indicators.
- Artwork presentation.

Read these values from NextUI's existing configuration, assets, or supported theme interfaces at runtime.

Do not hardcode the default NextUI color palette or bundle duplicate assets unnecessarily.

Changing the system theme must also change the appearance of the Moonlight Pak without requiring recompilation.

### Visual restrictions

Do not introduce:

- Custom Moonlight branding within the interface.
- Application-specific color schemes.
- Custom typography.
- Dashboard-style layouts.
- Custom navigation bars.
- Decorative gradients or shadows.
- Unnecessary cards or containers.
- Desktop-oriented interaction patterns.
- Custom splash screens.
- Animations inconsistent with NextUI.
- A separate theme selection system.

Any additional UI component required by Moonlight must follow the established NextUI component patterns.

### Interaction design

Match NextUI's native behavior for:

- Controller-based navigation.
- Selection and confirmation.
- Back navigation.
- Menu hierarchy.
- Contextual button hints.
- Text input and on-screen keyboards.
- Long-list scrolling.
- Settings adjustment.
- Confirmation dialogs.
- Error messages.
- Loading states.
- Returning to the system launcher.

Use the native NextUI settings interface as the visual reference for the streaming configuration screens.

Use the native game browser as the visual reference for the remote application and game library.

### Functional scope

The eventual frontend should support:

- Automatic host discovery.
- Manual host address entry.
- PIN-based pairing.
- Multiple saved hosts.
- Remote application and game browsing.
- Game artwork where available and consistent with system conventions.
- Streaming quality presets.
- Advanced streaming settings.
- Configurable controller mappings.
- Performance monitoring.
- In-stream menu.
- Disconnect and reconnect.
- Graceful error recovery.
- Appropriate lid closure, sleep, and wake handling.

Organize these features into simple hierarchical menus consistent with NextUI.

### Streaming interface

During active streaming, the video should occupy the entire display at its native resolution.

Do not render persistent UI elements over the stream by default.

Any in-stream menu should resemble NextUI's native emulator pause menu as closely as technically possible.

The optional diagnostic overlay should be lightweight, unobtrusive, and disabled by default.

Ensure that frontend rendering, animations, and inactive UI processes do not introduce unnecessary resource consumption or streaming latency.

### Development workflow

Support native macOS UI previews at the target resolution of 720 × 480.

Where possible, load the actual NextUI theme settings and assets into the desktop preview environment.

Capture reference screenshots of native NextUI screens and compare them with the Moonlight interface throughout development.

Document the selected UI toolkit, theme integration mechanisms, and component conventions in `docs/UI.md`.

### Acceptance criteria

The interface is considered complete only when:

1. The Pak visually resembles a native NextUI system utility.
2. Its appearance follows the active system theme.
3. Changing the system theme requires no changes to the Pak.
4. Navigation behaves consistently with native NextUI menus.
5. All functionality is accessible using the handheld's physical controls.
6. The frontend introduces no measurable unnecessary overhead during streaming.
7. The interface has been tested on the actual RG34XX-SP.
8. No independent application design system has been introduced.

The desired outcome is that a user unfamiliar with the project could reasonably assume Moonlight was included with NextUI itself.

## 9. Build and packaging requirements

Create a reproducible macOS-to-Linux development workflow.

Prefer a small set of intuitive commands, such as:

- `make doctor` — check development prerequisites.
- `make probe` — inspect the connected handheld.
- `make build` — cross-compile the project.
- `make deploy` — deploy a development build.
- `make logs` — retrieve diagnostic logs.
- `make test` — run automated tests.
- `make benchmark` — run supported performance benchmarks.
- `make package` — produce an installable Pak.

These commands are proposed interfaces and may be adjusted to suit the selected build system.

The intended installation location is:

`Tools/h700/Moonlight Next.pak/`

Verify the actual NextUI mount path, environment variables, Pak metadata schema, launch conventions, library paths, and writable configuration directories.

The packaged application should eventually contain the required launcher, metadata, executables, libraries, and resources.

Keep user configuration, pairing credentials, and certificates persistent across Pak updates.

Do not redistribute proprietary vendor libraries without verifying their redistribution terms. If required, provide a documented mechanism to obtain compatible libraries from the user's own firmware.

## 10. Development phases

### Phase 0 — Hardware reconnaissance and feasibility

- Inspect my macOS development environment.
- Determine whether ADB is available and whether the handheld is connected.
- Retrieve or request the Report Pak's diagnostic output.
- Inspect the installed NextUI version and base firmware.
- Determine the actual Linux kernel and executable ABI.
- Inspect available Cedar, V4L2, DRM, framebuffer, display engine, G2D, DMA-BUF, ION, and related interfaces.
- Inspect installed libraries and their dependencies.
- Identify display geometry, orientation, pixel formats, and available presentation interfaces.
- Identify controller input devices and mappings.
- Inspect ALSA devices and supported configurations.
- Compare the findings with relevant reference projects.
- Identify viable hardware decoding and rendering approaches.

Create a read-only device probing script that collects this information into a local diagnostic report.

Avoid collecting secrets, pairing certificates, Wi-Fi credentials, or unnecessary personal information.

### Phase 1 — Reproducible build and deployment

- Select and configure a verified compatible toolchain.
- Create a minimal C or C++ executable.
- Cross-compile it from macOS.
- Inspect its ELF architecture and dynamic dependencies.
- Deploy it to the handheld.
- Confirm that it executes correctly.
- Establish repeatable build, deployment, and logging workflows.

### Phase 2 — Functional streaming baseline

- Select or adapt a minimal existing Moonlight implementation.
- Establish host discovery, pairing, and application selection.
- Connect to Vibepollo.
- Request a 720 × 480 virtual display at 60 FPS.
- Establish working video, audio, and controller input.
- Use software decoding if necessary to establish a baseline.
- Record measured performance and known limitations.

### Phase 3 — Hardware decoding

- Implement or adapt a verified H700 hardware decoder backend.
- Test it independently using prerecorded H.264 elementary streams.
- Verify decoded output correctness, buffer lifecycle, and latency.
- Integrate the backend into the streaming engine.
- Compare performance against the software baseline.

### Phase 4 — Latency optimization

- Optimize the decoder-to-display path.
- Reduce unnecessary buffering.
- Benchmark frame presentation strategies.
- Tune audio buffers.
- Optimize controller input dispatch.
- Investigate scheduling and network behavior.
- Evaluate relevant Vibepollo-specific low-latency functionality.
- Measure improvements and regressions.

### Phase 5 — Native frontend

- Implement or adapt a NextUI-native interface.
- Add host management, pairing, game selection, settings, and performance monitoring.
- Handle streaming lifecycle and error states gracefully.

### Phase 6 — Packaging and reliability

- Produce an installable NextUI Pak.
- Verify clean startup and shutdown.
- Test disconnections, reconnections, sleep, lid closure, and crash recovery.
- Verify resource restoration.
- Document installation, troubleshooting, and known limitations.
- Review dependency licensing.
- Prepare the project for potential public distribution.

## 11. Engineering and collaboration rules

Follow these rules throughout development:

- Inspect existing code and documentation before implementing replacements.
- Do not invent hardware capabilities, APIs, ioctls, library symbols, build flags, or filesystem paths.
- Clearly distinguish verified facts, assumptions, hypotheses, and unresolved questions.
- Prefer small, testable changes over large speculative implementations.
- Do not create unnecessary abstractions or dependencies.
- Keep latency-sensitive code paths simple.
- Pin dependency versions or commit hashes for reproducible builds.
- Preserve third-party licenses and attribution.
- Never claim that hardware tests passed unless they were actually performed.
- Do not modify the handheld's firmware, bootloader, partitions, or system libraries without my explicit approval.
- Restrict deployments to verified Pak directories or designated temporary development directories.
- Ask for authorization before destructive actions, privileged host changes, or publishing code.
- When physical hardware interaction is required, give me exact commands and instructions.
- If the hardware is unavailable, continue with safe local development but clearly mark unverified functionality.
- Maintain a persistent project knowledge base so future Codex sessions can resume without reconstructing the entire investigation.

Maintain the following documentation:

- `README.md` — project overview and usage.
- `AGENTS.md` — persistent development instructions.
- `docs/ARCHITECTURE.md` — architectural decisions.
- `docs/HARDWARE.md` — verified hardware and firmware capabilities.
- `docs/RESEARCH.md` — findings from reference implementations.
- `docs/BUILD.md` — build and deployment workflow.
- `docs/BENCHMARKS.md` — methodology and measured results.
- `docs/ROADMAP.md` — current milestones and outstanding tasks.

Update documentation as decisions are made, not only at the end.

## 12. Your first task

Begin with Phase 0 and the initial project setup.

Do not attempt to implement the entire Moonlight client in the first session.

Specifically:

1. Inspect the current workspace and my macOS environment.
2. Identify installed and missing development dependencies.
3. Research the reference repositories and assess their relevance.
4. Create a concise technical feasibility assessment.
5. Determine which existing implementation is the strongest foundation for the project.
6. Initialize the project structure and persistent documentation if the workspace is empty.
7. Create a non-destructive device reconnaissance script.
8. Check whether the RG34XX-SP is accessible through ADB.
9. If accessible and authorized, collect hardware diagnostics.
10. If inaccessible, provide the precise instructions I need to connect it and collect the report.
11. Establish a prioritized list of technical unknowns.
12. Define the acceptance criteria for completing Phase 0 and beginning Phase 1.

Actively perform the safe research, workspace inspection, and file creation tasks available to you. Do not merely return a hypothetical development plan.

At the end of the first session, summarize:

- What you verified.
- What you implemented.
- What remains unknown.
- Which architectural approach you recommend and why.
- Which files you created or modified.
- What I need to do on the physical handheld.
- The next concrete development milestone.

Our first major technical objective is proving that we can reliably access the H700's hardware video decoder and present decoded frames with minimal latency. Everything else should build upon that foundation.
