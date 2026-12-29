<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 10 (OS stub and hardening), implemented and smoke-tested.
- **Done:**
  - Stage 8 renames and Windows/PortMaster sources are in the working tree.
  - Stage 9 Android foreground service, media session, audio focus,
    app-private import and JNI playback bridge are implemented. An unsigned
    arm64 APK was assembled and its archive checked.
  - Connected desktop protocol commands to the audio engine and shared the
    library selection and smart playback helpers with Android.
  - Added parser fuzzing, a 10,000-track search benchmark and a pinned
    Buildroot QEMU external tree with framebuffer and evdev output.
  - Rootless Podman works. The Android SDK is available at
    `~/.local/share/thoughtcrime-android-sdk`.
- **Verification:**
  - ASan/UBSan unit tests passed, including virtual-device playback and
    rating/block persistence and expiry.
  - A seeded 60-second parser fuzz run completed 171,391 inputs without a
    reported sanitizer error. A further 21-second run after persistence
    changes completed 47,436 inputs. A 32-second run covering the MP3,
    WAV and FLAC scan paths completed 2,038 inputs. Longer campaigns remain
    necessary.
  - Arch, Windows and PortMaster x86_64 builds succeeded. The Windows archive
    passed its system-DLL dependency check. The unsigned Android arm64 APK
    includes license texts. All generated package checksums passed.
  - The portable x86_64 binaries passed the glibc symbol check. Their highest
    required symbol was GLIBC_2.29. Arch and portable builds include X11
    support.
  - The latest Release search benchmark measured 0.50 ms median and
    0.83 ms p95 with 10,000 generated tracks on this host.
  - A five-second idle sample in the Debian container with a synthetic
    10,000-track library measured 848 KiB private memory for `moth`,
    8,880 KiB for `tpd`, and 0.0% CPU for both. This sample used Xvfb
    and a headless daemon on x86_64.
  - The Buildroot x86_64 image built offline and passed checksum checks.
    QEMU booted `moth` and `tpd`. The framebuffer was inspected through
    QEMU screenshots, and a simulated Tab key changed the selected tab.
- **Open problems:**
  - Windows and PortMaster hardware checks remain unverified.
    Windows global media keys and a real 640×480 PortMaster screenshot
    remain outstanding.
  - Android device playback, media controls, import, block expiry and
    other ABIs remain unverified.
  - Android currently uses the in-process JNI command bridge. The
    app-private Unix socket specified for external protocol clients remains
    unimplemented.
  - FLAC CPU on Cortex-A35 remains unmeasured. Repeat memory and idle
    measurements on target hardware. See [Testing](TESTING.md).
- **Next:** Review the hardware checklist. Stage 11 is optional and has not
  been started. Changes are written directly to the working tree.
- **Spec changes:** Use `mom` (Ministry of Metadata), `moth` (Ministry of
  Truth, Heightened), and `prefd`. The daemon reads legacy `moart.conf` if
  `moth.conf` is absent. Android builds require a user-installed SDK and
  NDK. Licenses, signing and publishing remain manual.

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
