<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 5 (`tpd`: LVGL on SDL2) — complete
- **Done:**
  - Saved approved `AGENTS.md`.
  - Fetched and pinned LVGL `v9.6.1` (MIT) and SDL2 `release-2.32.4` (zlib) in `third_party/` with licenses in `third_party/licenses/` and `third_party/PINS.md`.
  - Updated `packaging/containers/Containerfile.debian` with OS dev headers for static SDL2 + `xvfb`.
  - Implemented `tc_theme.{h,c}` (Jet Blue dark NeXTSTEP palette, 1 px two-tone bevels), `tc_model.{h,c}` (pure C11 virtualized 3-column filter, multi-word accent-folded search, desktop/`640x480`/`480x320` responsive layouts, keyboard/gamepad nav), `tc_client.{h,c}` (protocol v1 client), `src/ui/lv_conf.h` (LVGL 9.6.x config, wide Unicode font, zero C++/ThorVG), `tc_ui.{h,c}`, and `src/ui/main.c` (`tpd`).
  - Added `tests/test_ui_model.c` (layout breakpoints, L1/R1 nav, bevel pixel test, 50,000-track refilter/search/scroll).
  - Verified in Podman (`--network none`):
    - `./build test`: **1/1 passed** (3.22s, ASan/UBSan).
    - Release `tc_tests`: **50,000-track UI refilter + search = `4.42 ms`** (target: `< 30 ms` @ 10k).
    - `tpd` static binary size: **`3.0 MB`** (LVGL 9.6.1 + SDL2 2.32.4).
    - `tpd` peak RSS (desktop `960x600`): **`10.06 MB`** (target: `<= 24 MB`).
    - Captured screenshots in `dist/screenshots/`: `desktop_960x600.bmp`, `handheld_640x480.bmp`, `compact_480x320.bmp`.
- **Next:** Stage 6 (time, mood, and ratings views). Show short plan and wait for "go".
- **Open problems:**
  - Interactive GPU/display window launch under X11/Wayland and live physical gamepad input not tested (headless container verified software rendering + BMP screenshots).
  - `tpd` idle CPU under an interactive SDL event loop not yet measured in a live desktop session.
  - Real encoded `.flac`, `.mp3`, `.ogg`, `.opus` fixtures not yet decoded/gapless-tested end-to-end.
  - `debian/arm64` runtime test blocked (no `qemu-aarch64` binfmt on host).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Completed Stages 0–4 (`b429dd8`, `1678579`, `9055e43`, `2725174`, `0e68c70`).
- **2026-12-27:** Saved `AGENTS.md`. Completed Stage 5: pinned LVGL `v9.6.1` and SDL2 `release-2.32.4`; fixed `LV_USE_SCALE 0`, `LV_COLOR_FORMAT_DEFAULT`, and `lv_obj_set_scrollable` for LVGL 9.6.1. `./build test` passed (3.22s, ASan/UBSan). Release 50k search `4.42 ms`, `tpd` peak RSS `10.06 MB`, static binary `3.0 MB`. Captured `960x600`, `640x480`, and `480x320` BMP screenshots.
