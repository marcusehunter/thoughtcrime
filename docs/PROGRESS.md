<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 1 (`recdep` and the library) — complete
- **Done:**
  - Wrote `docs/LIBRARY_FORMAT.md` (`.tclib` v1, little-endian fixed records, string table, lowercase accent-folded search text, ReplayGain `-18 LUFS` / Opus `R128` + header output gain, atomic `library-N.tclib` -> `current` publication).
  - Fetched and pinned `dr_libs`, `libebur128` v1.2.6, `libogg` 1.3.5, `libvorbis` 1.3.7, `opus` 1.5.2, and `opusfile` 0.12 in `third_party/` with license texts in `third_party/licenses/` and `third_party/PINS.md`.
  - Implemented `tc_text.{h,c}` (search folding + FNV-1a 64-bit hash), `tc_library.{h,c}` (Cardputer-safe buffer/non-mmap reader + writer), `tc_id3.{h,c}` (bounds-checked ID3v1/v2 + ReplayGain/R128), `tc_mood.{h,c}` (`energy`/`brightness` in `-1..1`), `tc_audio_scan.{h,c}` (FLAC, MP3, Ogg Vorbis, Opus, WAV), `tc_scanner.{h,c}` (incremental rescan, album artist grouping, atomic publish), and `recdep --scan`.
  - Verified: `./build test` (**1/1 passed**, ASan/UBSan, `--network none`) and `./build debian --arch x86_64` built cleanly.
- **Next:** Stage 2 (audio engine). Show short plan and wait for "go".
- **Open problems:**
  - Confirm copyright name in `NOTICE` (`Marcus "Vũ" Edwin Hunter`).
  - End-to-end decoding tests with real encoded `.flac`, `.mp3`, `.ogg`, and `.opus` fixtures were **not** run yet (only real `.wav`, corrupt files for all 5 formats, truncated ID3v2, and Opus R128 formula unit test).
  - `debian/arm64` runtime test blocked (no `qemu-aarch64` binfmt on host).
  - No `AGENTS.md` yet (deferred until after Stage 4).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Completed Stage 0 (`b429dd8`).
- **2026-12-27:** Completed Stage 1. Wrote `docs/LIBRARY_FORMAT.md`, pinned all 6 third-party libraries (licenses in `third_party/licenses/`), implemented `tc_library`, `tc_text`, `tc_id3`, `tc_mood`, `tc_audio_scan`, `tc_scanner`, and `recdep --scan`. Fixed `M_PI` (`_GNU_SOURCE`) for `tc_ebur128`, upstream C extensions for `libvorbis` (`alloca`), `OV_EXCLUDE_STATIC_CALLBACKS` in `tc_audio_scan.c`, and filtered third-party `EXCLUDE_FROM_ALL` tests from `ctest`. Verified `./build test` (ASan/UBSan) and `./build debian --arch x86_64`.
