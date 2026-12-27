<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# AGENTS.md — Thoughtcrime

## Build & Test Commands (all run in rootless Podman)
- `./build --list` — list all targets, formats, and architectures
- `./build doctor` — check Podman, rootless mode, binfmt, and cached images
- `./build test` — build & run `unit_tests` with ASan/UBSan (`--network none`)
- `./build debian --arch x86_64|arm64` — build split `.deb`s in `dist/debian/<arch>/`
- `./build arch --arch x86_64` — build `PKGBUILD`, `.SRCINFO`, `.pkg.tar.zst`
- `./build portable --arch x86_64` — build Debian 11 snapshot binaries (checks glibc <= 2.30)
- `thoughtcrime-sim` — built via CMake target `thoughtcrime-sim` in Release container

Never touch the host system for builds/tests; fetch first, compile with `--network none`.

## Layout
- `src/platform/` — ONLY place for POSIX.1-2008 / OS APIs (`tc_platform.{h,c}`)
- `src/common/` — pure C11 shared code: `tc_version.h`, `tc_text.{h,c}`, `tc_library.{h,c}`, `tc_config.{h,c}`, `tc_smart.{h,c}`
- `src/scan/` — `recdep` scanner: `tc_id3.{h,c}`, `tc_mood.{h,c}`, `tc_audio_scan.{h,c}`, `tc_scanner.{h,c}`, `tc_third_party_impl.c`, `main.c`
- `src/daemon/` — `moart` daemon & audio engine: `tc_ring.{h,c}`, `tc_decoder.{h,c}`, `tc_audio_engine.{h,c}`, `tc_audio_output_ma.c`, `tc_state.{h,c}`, `tc_protocol.{h,c}`, `main.c`
- `src/ui/` — `tpd` (LVGL 9.6.1 + SDL2): `lv_conf.h`, `tc_theme.{h,c}`, `tc_model.{h,c}`, `tc_client.{h,c}`, `tc_ui.{h,c}`, `main.c`
- `src/settings/` — `thoughtcrime-settings` (Stage 7)
- `tests/` — C11 test runner (`test_runner.c`, `test_platform.c`, `test_library.c`, `test_audio_engine.c`, `test_protocol.c`, `test_smart.c`, `test_ui_model.c`)
- `tools/` — `thoughtcrime-sim.c`
- `third_party/` — pinned static sources (`dr_libs`, `libebur128`, `libogg`, `libvorbis`, `opus`, `opusfile`, `miniaudio`, `lvgl`, `sdl2`), `PINS.md`, and `licenses/`
- `packaging/` — `containers/`, `common/` (desktop, icon, `moart.service`), `arch/` (`PKGBUILD`, `.SRCINFO`)
- `docs/` — `SPEC.md` (source of truth), `PROGRESS.md`, `BUILD.md`, `LIBRARY_FORMAT.md`, `API.md`

## Rules
- ISO C11, no C++ (only Java is thin Android layer). Project code builds with `-std=c11 -pedantic -Wall -Wextra -Werror`.
- License: PolyForm Noncommercial 1.0.0 (`LICENSE.md`, `NOTICE`). Add SPDX header to every file we write. Third-party code keeps its own license in `third_party/licenses/`.
- Light: no polling loops, no allocation/locks in audio callback, no tag parsing/analysis in `moart`/`tpd`, no LVGL object per track.
- Never modify user's music. Treat tags, config, and socket input as untrusted. Write state files atomically.
- Cardputer-safe core: library, shuffle, and protocol must work without mmap, separate processes, or large heap.
- Reproducible builds: `SOURCE_DATE_EPOCH`, `-ffile-prefix-map`, sorted lists.
- Update `docs/PROGRESS.md` on any meaningful change; never claim a platform/format works if not actually run.

## Mistakes to Avoid
- Do NOT set `CMAKE_C_EXTENSIONS OFF` globally before `add_subdirectory(third_party/...)` — `libvorbis` needs `alloca`. Keep strict `-std=c11 -pedantic` on `tc_options`.
- Define `_GNU_SOURCE` only on `tc_ebur128` for `M_PI`.
- Define `OV_EXCLUDE_STATIC_CALLBACKS` before `#include "vorbis/vorbisfile.h"` to avoid `-Werror=unused-variable`.
- Run CTest with `-R '^unit_tests$'` so unbuilt third-party `EXCLUDE_FROM_ALL` tests don't fail.
- `debian:bullseye-security` is EOL (404); `Containerfile.portable` aligns `libc6`/`perl-base` to `bullseye` main.
- In LVGL 9.6.1: define `LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888` (not `LV_COLOR_DEPTH`), set `LV_USE_SCALE 0` if `LV_USE_LINE 0`, and use `lv_obj_set_scrollable(obj, false)` instead of `lv_obj_clear_flag`.
- Check `git status` before committing so `dist/` never gets committed.
