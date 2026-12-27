<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 4 (smart shuffle) — complete (awaiting `AGENTS.md` approval before saving)
- **Done:**
  - Implemented pure ISO C11 listening algorithm in `src/common/tc_smart.{h,c}` (injected clock + seed, zero OS dependencies, Cardputer-safe, sparse track context cells, 180-day decay, exact evidence/theta/fit/freshness/time-split/mood-quad formulas, 90-day confidence z-test, `events.log` append & rebuild, `WHY` formatting).
  - Added `tests/test_smart.c` and `tools/thoughtcrime-sim.c` (built by CMake).
  - Verified in Podman (`--network none`):
    - `./build test`: **1/1 passed** (3.57s, ASan/UBSan/LSan).
    - `thoughtcrime-sim` (Release):
      - 20 seeds: smart skip rate `0.265` vs control `0.550` (**20/20 wins**).
      - Taste flip: skip rate `0.626` -> relearned `0.457`.
      - No-preference false confidence: **0/20 seeds (0.0%)**.
      - 50,000-track single pick: **7.850 ms**.
  - Drafted `AGENTS.md` for user review (NOT yet written to disk).
- **Next:** Save approved `AGENTS.md`, then start Stage 5 (`tpd`: LVGL on SDL2). Show short plan and wait for "go".
- **Open problems:**
  - Confirm copyright name in `NOTICE` (`Marcus "Vũ" Edwin Hunter`).
  - `tc_smart` is implemented and tested as a pure module; wiring `TOP`/`WHY` live track data from `moart`'s `events.log` into the daemon loop can be finalized alongside Stage 5/6 UI.
  - Real encoded `.flac`, `.mp3`, `.ogg`, `.opus` fixtures not yet decoded/gapless-tested end-to-end.
  - `debian/arm64` runtime test blocked (no `qemu-aarch64` binfmt on host).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Completed Stages 0 (`b429dd8`), 1 (`1678579`), 2 (`9055e43`), and 3 (`2725174`).
- **2026-12-27:** Completed Stage 4. Implemented `tc_smart.{h,c}`, `tests/test_smart.c`, and `tools/thoughtcrime-sim.c`. `./build test` passed (3.57s, ASan/UBSan). Simulator: 20/20 smart wins (`0.265` vs `0.550`), taste flip relearned (`0.626` -> `0.457`), `0.0%` false confidence on no-preference listener, `7.850 ms` for one 50,000-track pick. Drafted `AGENTS.md` for approval before saving.
