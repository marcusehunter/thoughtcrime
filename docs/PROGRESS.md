<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 7 (`thoughtcrime-settings`) — complete
- **Done:**
  - Implemented `src/settings/tc_ini_edit.{h,c}` (comment-, blank-line-, and unknown-key-preserving INI editor for `moart.conf`, `recdep.conf`, `moods.conf`; byte-for-byte load+save round-trip; strict validation refusing bad values with reasons; refuses `volume`/`shuffle`/`repeat` so they stay in player state; atomic save).
  - Updated `src/settings/main.c` (`--get`, `--set`, `--version`, `--help`).
  - Added `tests/test_settings.c`.
  - Verified `./build test` (**1/1 passed**, 3.14s, ASan/UBSan/LSan, `--network none`).
- **Next:** Stage 8 (Windows and PortMaster). Show short plan and wait for "go".
- **Open problems:**
  - Interactive `tpd` Settings button check (when `thoughtcrime-settings` is installed) and `RELOAD` trigger on live `moart` not yet exercised inside a desktop session.
  - Real encoded `.flac`, `.mp3`, `.ogg`, `.opus` fixtures not yet decoded/gapless-tested end-to-end.
  - `debian/arm64` runtime test blocked (no `qemu-aarch64` binfmt on host).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Completed Stages 0–6 (`b429dd8`, `1678579`, `9055e43`, `2725174`, `0e68c70`, `bc7c5fe`, `6013447`).
- **2026-12-27:** Completed Stage 7. Added `src/settings/tc_ini_edit.{h,c}`, updated `src/settings/main.c`, and added `tests/test_settings.c`. Verified `./build test` (3.14s, ASan/UBSan, `--network none`).
