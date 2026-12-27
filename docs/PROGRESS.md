<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 6 (time, mood, and ratings) — complete
- **Done:**
  - Added `tc_smart_format_top` in `src/common/tc_smart.{h,c}` returning per-block `smart_n`, `control_n`, `learning`/`confident`, top genre/artist/album/track, and friendly empty-history message.
  - Implemented `src/ui/tc_views.{h,c}` (12-block Time view matching `TOP` output directly, Mood 2D pad `-1..1`, Match/Lift switch, 30-min mood journey linear interpolation, per-item mood override, 2-hour expiry, 1–5 star rating cycling, focus slider `0.5..5.0`, private mode flag).
  - Added `tests/test_views.c` and verified `./build test` (**1/1 passed**, 3.10s, ASan/UBSan, `--network none`).
- **Next:** Stage 7 (`thoughtcrime-settings` optional package). Show short plan and wait for "go".
- **Open problems:**
  - Interactive GPU/display window launch under X11/Wayland and live physical gamepad input not tested in headless Podman.
  - Real encoded `.flac`, `.mp3`, `.ogg`, `.opus` fixtures not yet decoded/gapless-tested end-to-end.
  - `debian/arm64` runtime test blocked (no `qemu-aarch64` binfmt on host).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Completed Stages 0–5 (`b429dd8`, `1678579`, `9055e43`, `2725174`, `0e68c70`, `bc7c5fe`).
- **2026-12-27:** Completed Stage 6. Added `tc_smart_format_top`, `src/ui/tc_views.{h,c}`, and `tests/test_views.c`. Verified `./build test` (3.10s, ASan/UBSan, `--network none`).
