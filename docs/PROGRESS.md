<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 10, plus a review pass (2026-12-29): rename, background daemon,
  usable player window, one build image. Stage 11 (Cardputer) not started.
- **Done this pass:**
  - Ministry of Music renamed to Ministry of Metadata.
  - `tpd` starts `moth` detached; `moth` has a tray icon, `--detach`,
    `--stop` and clean signal handling; the player or the user can stop it.
  - `tpd` could only draw the library before; it is now a usable player.
  - Fixed: NEXT ignored shuffle, TOP and WHY were stubs, album shuffle ran in
    file order, seeking reported position 0.
  - All container targets use one Debian 13 + Nix image. Fixed: portable and
    PortMaster builds did not target an old glibc; PortMaster lacked headers
    for its only video driver; ARM and 32-bit x86 Debian packages had no ALSA
    or X11.
- **Verification (2026-12-29):** Debian 13 and the Nix cache were unreachable,
  so the Containerfile was built on an Ubuntu 24.04 stand-in.
  - In it: ASan/UBSan tests, all four Debian packages, the Arch packages, a
    61-second fuzz run (24,499 inputs) and the search benchmark (0.33 ms
    median, 10,000 tracks) succeeded.
  - Portable and PortMaster compile steps ran in it with zig 0.13 from PyPI;
    highest glibc symbol 2.29. Tests passed on x86_64, and under QEMU on arm64
    and arm. The portable player started its daemon under Xvfb.
  - The tray was tested over a private D-Bus with a test watcher, not on a
    real desktop.
  - Windows x86_64 cross-compiled with Ubuntu's MinGW; nothing was run.
- **Open problems:**
  - Not run since the container change: `./build portable`, `portmaster`,
    `windows` and `android` through their Nix shells, and `os`.
  - No check on Windows, Android or handheld hardware, or a real Debian 13.
  - No CJK glyphs in the player font.
  - Per-item mood override and mood journeys are not implemented. The queue
    cannot remove a single entry. TOP gives one item per category per time
    block.
  - Android still uses the in-process JNI bridge, not the specified socket.
  - FLAC CPU on Cortex-A35 is unmeasured.
- **Next:** run every `./build` target on a real host, then the hardware
  checklist in [Testing](TESTING.md). Choose quality-of-life items. Stage 11
  is optional; ask first.
- **Changes to the spec:** `mom` (Ministry of Metadata), `moth` (Ministry of
  Truth, Heightened) and `prefd`; `moart.conf` is read if `moth.conf` is
  absent. One Debian 13 + Nix image instead of per-distribution containers.
  zig cc with glibc 2.30 instead of a Debian 11 snapshot. A DejaVu fallback
  font covers Greek and Cyrillic. The licences of the embedded fonts are in
  `third_party/licenses-exempt/`, exempt from PolyForm. Android needs a
  user-installed SDK and NDK. Licenses, signing and publishing stay manual.

## Log

- **2026-12-27:** Completed Stages 0–6 (`b429dd8`, `1678579`, `9055e43`, `2725174`, `0e68c70`, `bc7c5fe`, `6013447`).
- **2026-12-27:** Completed Stage 7. Added `src/settings/tc_ini_edit.{h,c}`, updated `src/settings/main.c`, and added `tests/test_settings.c`. Verified `./build test` (3.14s, ASan/UBSan, `--network none`).

- **2026-12-28:** Began Stage 8 and prepared the cumulative patch. Rootless
  Podman failed at namespace setup before the test build. Review found that
  the earlier daemon does not connect playback state to the audio engine.
  No platform build or hardware result is claimed.

- **2026-12-28:** Continued directly in the working tree at the user's request.
  Removed the previously generated patch. Began Stage 9 and added Android
  service, JNI and build sources. Podman still fails at namespace setup.
  No platform build or device result is claimed.

- **2026-12-28:** Restored Podman access and verified the x86_64 Arch,
  Windows and PortMaster builds and the arm64 Android APK. Connected
  playback to the desktop daemon, added persistent ratings and expiring
  blocks, and completed the Stage 10 QEMU framebuffer smoke test. Device
  playback and the remaining performance targets still need testing.

- **2026-12-28:** Paused feature work and documented build, installation,
  configuration and everyday use. Updated the API transport description to
  reflect the Android JNI implementation. No new platform verification was run.

## Documentation handoff

- Reworked `README.md` with the program names, Linux quick start and links to
  the build, configuration, testing, API and design documents.
- Updated `docs/BUILD.md` with available targets, verified architectures,
  limitations, Podman prerequisites, output locations and Android signing
  instructions. `./build all` covers the default desktop targets and tests.
  Android, OS, fuzzing and measurements run separately.
- Added `docs/CONFIGURATION.md` with scan and playback instructions, controls,
  platform paths, configuration defaults and ranges, `prefd` examples and a
  Linux reload example. Named mood points are parsed, while per-track overrides
  and a named-point editor remain unimplemented.
- Corrected `docs/API.md` to describe Android's in-process JNI bridge and the
  absence of a Cardputer transport.
- Checked local Markdown links and ran `git diff --check` successfully. This
  documentation pass did not run builds or device tests. Previous verification
  results and outstanding hardware checks above still apply.
- Feature development is paused at the user's request. Future agents should
  consult `docs/SPEC.md`, this log and `docs/TESTING.md` before continuing.
  Keep changes in the local working tree, update this log after meaningful
  changes, and leave commits and pushes to the user.
