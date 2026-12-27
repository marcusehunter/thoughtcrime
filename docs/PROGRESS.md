<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 2 (audio engine) — complete
- **Done:**
  - Fetched and pinned `miniaudio` 0.11.21 (`third_party/miniaudio/miniaudio.h`, license in `third_party/licenses/miniaudio-LICENSE.txt`, updated `third_party/PINS.md`).
  - Implemented `tc_ring.{h,c}` (lock-free ISO C11 atomic SPSC float ring buffer, zero malloc/locks in callback).
  - Implemented `tc_decoder.{h,c}` (unified interface for FLAC, MP3 with LAME/Xing delay & padding trimming, WAV, Ogg Vorbis with end trim, Opus with pre-skip & end trim via `opusfile`).
  - Implemented `tc_audio_engine.{h,c}` (fixed output rate + linear resampler, 1000 ms gapless ring buffer, open next track 5 s early, ReplayGain `track`/`album`/`off` + preamp + clip prevention, post-buffer volume, 10 ms fade-out + flush on skip/seek) and `tc_audio_output_ma.c` (`miniaudio` backend).
  - Verified: `./build test` (**1/1 passed**, 3.56s, ASan/UBSan, `--network none`). Covers ring buffer wrap-around, RG/preamp/clip prevention, lossless split sine wave gapless join (0 added/lost samples, max error < 0.0002), post-buffer volume, 10 ms fade-out, and 30-minute continuous playback (86.4M frames, 0 underruns).
- **Next:** Stage 3 (`moart` daemon and protocol). Show short plan and wait for "go".
- **Open problems:**
  - Confirm copyright name in `NOTICE` (`Marcus "Vũ" Edwin Hunter`).
  - Live hardware playback through `miniaudio` not run (headless Podman).
  - Real encoded `.flac`, `.mp3`, `.ogg`, `.opus` fixtures not yet decoded/gapless-tested end-to-end (lossy tolerance not empirically measured yet; lossless WAV verified bit-exact with 0 added/lost samples).
  - `debian/arm64` runtime test blocked (no `qemu-aarch64` binfmt on host).
  - No `AGENTS.md` yet (deferred until after Stage 4).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Completed Stage 0 (`b429dd8`) and Stage 1 (`1678579`).
- **2026-12-27:** Completed Stage 2. Pinned `miniaudio` 0.11.21, added `tc_ring`, `tc_decoder`, `tc_audio_engine`, `tc_audio_output_ma`, and `tests/test_audio_engine.c`. All tests passed on first run under ASan/UBSan (3.56s), including split sine gapless join (0 added/lost samples) and 30-minute playback simulation (0 underruns).
