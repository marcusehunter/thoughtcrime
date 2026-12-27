<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 3 (`moart` daemon and protocol) — complete
- **Done:**
  - Wrote `docs/API.md` (UTF-8 tab-separated protocol v1, all 25 commands, `OK`/`ERR`/`.`/`EV`, `moart.conf`, `moods.conf`).
  - Implemented `tc_config.{h,c}` (INI parser for `moart.conf`/`moods.conf`, works when absent, reports bad lines without failing startup).
  - Implemented `tc_state.{h,c}` (atomic `state` persistence) and `tc_protocol.{h,c}` (Cardputer-safe pure command dispatcher for all commands).
  - Added owner-only Unix socket (`0600`), single-instance lock (`fcntl` write lock), and `poll()` helper in `src/platform/tc_platform.{h,c}`.
  - Implemented multi-client `moart` daemon in `src/daemon/main.c` with `EV` broadcast, oversized-line guard, config reload, and atomic state save.
  - Added `tc_audio_device_start_null` (`miniaudio` null virtual backend) and verified real audio thread invokes `tc_engine_render_callback` under ASan/UBSan.
  - Verified: `./build test` (**1/1 passed**, 2.88s, ASan/UBSan, `--network none`); live `moart` in fresh Debian 12 container (`socket mode: 600`, single-instance lock OK, two concurrent clients + `EV` push + 5000-byte `ERR TOO_LONG` + `ERR BAD_CMD` OK, restart restored `37 plain all match 3.00 1`).
- **Next:** Stage 4 (smart shuffle, `events.log`, `tools/thoughtcrime-sim`, then draft `AGENTS.md` to show before saving). Show short plan and wait for "go".
- **Open problems:**
  - Confirm copyright name in `NOTICE` (`Marcus "Vũ" Edwin Hunter`).
  - Windows named pipe IPC is planned for Stage 8.
  - Live hardware audio output not run (tested with `miniaudio` null virtual device instead).
  - Real encoded `.flac`, `.mp3`, `.ogg`, `.opus` fixtures not yet decoded/gapless-tested end-to-end.
  - `debian/arm64` runtime test blocked (no `qemu-aarch64` binfmt on host).
  - No `AGENTS.md` yet (will be drafted at the end of Stage 4 and shown before saving).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Completed Stages 0 (`b429dd8`), 1 (`1678579`), and 2 (`9055e43`).
- **2026-12-27:** Completed Stage 3. User asked to test on virtual devices where possible; added `miniaudio` null virtual device test in `test_protocol.c` and verified real audio thread callback under ASan/UBSan. Live `moart` socket integration test in fresh Debian 12 container passed (`0600` socket, single-instance lock, multi-client + `EV` broadcast, malformed/5000-byte input, restart state restore).
