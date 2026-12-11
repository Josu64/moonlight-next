# Project instructions

Read [DevelopmentPlan.md](DevelopmentPlan.md), [docs/HARDWARE.md](docs/HARDWARE.md), and [docs/ROADMAP.md](docs/ROADMAP.md) before choosing a target ABI, device interface, or milestone.

- Before changing streaming settings or their storage, read [the settings handoff](docs/HANDOFF.md#streaming-settings) and [the settings architecture](docs/ARCHITECTURE.md#streaming-settings).
- Before changing controller input, the stream overlay, or input timing, read [the dedicated controller reader handoff](docs/HANDOFF.md#dedicated-controller-reader) and [its architecture](docs/ARCHITECTURE.md#dedicated-h700-controller-reader). Preview has a per-PC opt-in that routes the built-in controller through evdev independently of SDL presentation.
- Keep Windows SSH aliases, LAN addresses, and capture paths in the ignored `.local/` directory.
- Verify API, ioctl, path, and ABI assumptions against the installed firmware and pinned upstream source. Keep device observations distinct from upstream results and hypotheses.
- Keep device inventory read-only. Use ADB by default, and keep raw diagnostics, credentials, certificates, and device-specific vendor libraries out of Git.
- Confine development deployment to a verified temporary directory or the Pak directory. Get explicit approval for firmware, bootloader, partition, or system-library changes and for publishing code.
- Preserve upstream licenses and attribution. Confirm the license and provenance of every dependency before incorporating it.
- Update the hardware notes, research, and roadmap as experiments establish new evidence. Record the device build, software revisions, and measurement method with each benchmark.

## Settings navigation

- Keep one draft for each Settings or PC Settings session, shared by its submenus. **Start · Save** on any settings screen saves the whole draft and returns to PC selection.
- **B · Back** from a submenu keeps its edits in the draft and returns to the parent. **B · Back** from the top-level settings screen discards the draft. Keep the draft available if a save fails.

## Local commits

- Make a local commit when a requested change is complete, unless the maintainer asks otherwise. On longer tasks, commit completed changes separately when each can be reviewed on its own.
- Review the diff, run the relevant checks available to you, and report any checks that remain pending. Stage only changes belonging to the task. Use a commit message that describes the change.

## Handheld test launch

- Use **Tools → Moonlight Test** to validate candidate changes involving the UI, **B**, **M**, the volume or power buttons, or button chords. Use console-launched streams with the Developer Pak open only for quick checks of ordinary gameplay inputs.
- Build Moonlight Test from the same source and launcher as Moonlight Next, with separate userdata and logs. Validate the batch in Moonlight Test, then promote all changes in the batch together, bump the Moonlight Next version once, and smoke-test the regular Pak. See the [handheld testing workflow](docs/BUILD.md#handheld-testing-workflow).

## Hands-on testing

- For any test that needs an operator at the handheld, Windows PC, or phone, prepare the build, scripts, fixtures, and logs first. End the turn with a short checklist of what to have ready before resuming.
- Wait for explicit confirmation that the operator is ready before starting a stream, a countdown, or any other time-sensitive part of the test. Agreement to try a test means prepare it.
- During a session, coordinate each recording pass with the operator. Start the next pass once the operator confirms readiness. If the session is paused or moved to another day, use the same preparation and ready handshake.
- Run unattended checks directly when they only need the handheld and can proceed without an operator. Assume the handheld is available and check ADB. If it disconnects or is unavailable, ask the operator to reconnect it while continuing any work that can run locally.
