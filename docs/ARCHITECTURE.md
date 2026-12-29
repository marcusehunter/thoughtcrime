<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Architecture and current implementation

Snapshot: `main`, reviewed 2026-12-29. This describes implemented code, not
all features in the original plan. See [BUILD.md](BUILD.md) for target status
and [PROGRESS.md](PROGRESS.md) for dated verification results.

## At a glance

- `mom` — scans music and publishes a versioned `.tclib` library.
- `moth` — decodes and plays music; owns queue, state and smart-shuffle data.
- `tpd` — browses the library and controls `moth` through local IPC.
- `prefd` — optional CLI for editing INI configuration files.
- Desktop playback survives closing `tpd`; Android uses a foreground service
  and an in-process JNI bridge instead of the desktop process/socket layout.

## Data flow

1. `mom` scans audio files and writes `library-N.tclib`, then updates `current`.
2. `moth` reads the active library, decodes audio and writes playback/learning
   state under the platform state directory.
3. `tpd` reads the library directly and sends control commands to `moth`.
4. `prefd` edits existing config files; the daemon can reload them.

## Source tree

- `src/common/` — version/text helpers, config parser, library format and
  smart-shuffle algorithm.
- `src/scan/` — metadata readers, audio analysis, mood estimation and scanner.
- `src/daemon/` — decoders, ring buffer, audio engine, playback, state and IPC.
- `src/ui/` — LVGL theme/views, player model, daemon client and SDL2 UI loop.
- `src/settings/` — INI editing library and `prefd` CLI.
- `src/platform/` — POSIX/Windows APIs, IPC, tray and framebuffer integration.
- `android/` — manifest, import/player activities and playback service.
- `tests/`, `tools/` — unit tests, simulator and benchmark.
- `third_party/` — pinned codec, audio/UI libraries and fonts.
- `packaging/`, `nix/`, `os/` — packages, toolchains, Buildroot and QEMU.

Third-party versions and licenses are listed in
[`third_party/PINS.md`](../third_party/PINS.md).

## Scanning and library

`mom --scan <music-directory> [--out <state-directory>]` recognises these
extensions (case-insensitive):

- FLAC (`.flac`)
- MP3 (`.mp3`)
- Ogg Vorbis (`.ogg`, `.oga`)
- Opus (`.opus`)
- WAV (`.wav`)

The scanner:

- walks regular files in sorted path order;
- extracts tags and audio properties without modifying source files;
- reuses prior metadata when path, size and modification time match;
- creates a 64-bit track ID from audio payload data, ignoring tags where the
  container format allows it;
- stores lowercase/accent-folded search text;
- reads ReplayGain tags or measures loudness with libebur128 against `-18 LUFS`;
- estimates mood coordinates from loudness/onset density (energy) and
  high-frequency energy/zero-crossing rate (brightness).

Mood estimation is a lightweight heuristic, not key detection or a model of
musical meaning. Incremental reuse is based on path/size/mtime, not a full
re-hash of every unchanged file.

The `.tclib` v1 format uses explicit little-endian serialization. Readers
validate offsets, counts, string references and total size. Publication is
atomic and generation-based:

1. Write `library-N.tclib.tmp`.
2. Rename it to `library-N.tclib`.
3. Atomically replace `current` with the active filename.

Old generations are retained so readers can continue using a previously
opened or mapped library. See [LIBRARY_FORMAT.md](LIBRARY_FORMAT.md) for the
binary layout.

## Playback and audio engine

- Decoders support FLAC, MP3, WAV, Ogg Vorbis and Opus.
- Desktop audio output uses miniaudio; Android sends native PCM to
  `AudioTrack`.
- Defaults: 48 kHz, stereo, 1,000 ms ring buffer. Configurable ranges are
  8–384 kHz and 50–10,000 ms.
- Producer-side code decodes, resamples, applies ReplayGain/preamp/clipping
  prevention and fills the ring buffer.
- The next track is opened five seconds before the current track ends.
- The render callback only consumes buffered PCM, applies volume and handles
  short fades. It must never allocate or lock.
- Skip/seek uses a 10 ms fade-out before flushing buffered audio.
- Desktop IPC uses an owner-only Unix socket or Windows named pipe. The daemon
  has a single-instance lock and optional tray integration.

See [API.md](API.md) for protocol details.

## Player interface

The desktop UI uses LVGL 9.6.1 with SDL2, a software renderer and a default
960×600 window. The interface includes smaller 640×480 and 480×320 layouts.

- **Library:** genre/artist/album navigation, tracks, search and track actions.
- **Time:** twelve weekday/weekend four-hour blocks, learning status and top
  genre/artist/album/track summaries.
- **Mood:** energy/brightness pad, named `moods.conf` points, Match/Lift,
  focus, ratings and private mode.
- **Queue:** queued tracks and queue controls.

Keyboard, mouse and SDL game-controller input are implemented. `--screenshot`
can render a BMP without a physical display. CJK glyph coverage is absent.

## Smart shuffle

The algorithm lives in `src/common/tc_smart.c` as a portable C11 module with a
seedable PRNG and injected timestamps.

- **Taste hierarchy:** global prior → genre → artist → album → sparse track
  evidence. Ratings influence the track-level prior.
- **Time context:** six four-hour blocks for weekdays and six for weekends;
  the listening day starts at 04:00 local time.
- **Mood context:** four energy/brightness quadrants plus a "not set" bucket.
- **Evidence decay:** historical evidence has a 180-day half-life.
- **Recent history:** up to 50 recent tracks are excluded, bounded to at most
  one quarter of the library; artists in the recent window receive a 0.2
  weight multiplier.
- **Exploration:** 10% of automatic selections are uniform control picks.
- **Inspection:** `WHY` reports the current pick's factors; `TOP` reports one
  best item per category for a time block (not a full ranked list).

For `p = heard_ms / total_ms`, evidence is recorded as follows:

| Event | Value | Taste weight | Context weight |
| --- | ---: | ---: | ---: |
| Manually selected | 1 | 2 | 1.5 |
| Finished (at least 90%) | 1 | 1 | 1 |
| Late skip (75–90%) | 1 | 0.5 | 0.5 |
| Mid-track skip | `p` | 0.25 | 0.5 |
| Early skip (`p < 0.25`, or under 30 s and `p < 0.5`) | 0 | 0.25 | 1 |
| Pause, quit, decode error or unplug | none | 0 | 0 |

In-order album playback is down-weighted. Automatic repeats and private-mode
listening do not update learning. The rated taste estimate is

\[
\theta = \frac{S + 10R + 5\theta_{parent}}{N + 15},
\qquad R = \frac{stars - 1}{4}.
\]

Without a rating, omit the `10R` and `10` terms. Time/mood fit is shrunk
against the parent estimate (strength 8) and clamped to 0.25–4. Sound match
compares a track's estimated mood with the current mood or learned vibe.

The candidate weight is

\[
W = (\theta \cdot T \cdot M \cdot S_m)^{focus}
    \cdot F \cdot \frac{1}{\sqrt{A}} \cdot P_a,
\]

where `T` is time fit, `M` mood fit, `S_m` sound match, `F` freshness, `A`
artist catalogue size and `P_a` the recent-artist penalty. Focus defaults to
2.0 (range 0.5–5.0). Freshness increases with time since last play and has a
small floor.

A time block is marked confident only after at least 100 smart picks and 20
control picks in the 90-day window, with a smart/control early-skip difference
above 1.64 standard errors. Otherwise it remains in learning mode.

`events.log` is append-only and rebuilds learning statistics at daemon startup.
The separate `state` file stores playback preferences, queue, ratings, blocks
and current mood. State writes are atomic. Private mode suppresses learning
records; it is not filesystem encryption or a broader privacy boundary.

## Configuration and state

- `moth.conf` — daemon/tray behavior, audio output and shuffle defaults.
- `moods.conf` — up to 32 named energy/brightness points.
- Legacy fallback: `moart.conf` is read when `moth.conf` is absent.
- Missing files use built-in defaults; invalid recognised values are reported
  and skipped, while unknown keys are ignored.
- `prefd` edits existing INI files and atomically saves them while retaining
  unrelated lines and comments.
- A player-set mood expires after two hours. `BLOCK ... today` expires at the
  next local 04:00 boundary; `never` persists until removed.
- The queue protocol supports add, clear and list; removing one arbitrary
  queue entry is not implemented.

See [CONFIGURATION.md](CONFIGURATION.md) for paths and accepted values.

## Platform status and limits

- **Linux desktop:** POSIX IPC, miniaudio, SDL2/LVGL and optional
  StatusNotifierItem tray. A compatible tray host is required.
- **Windows:** named-pipe IPC, path/process integration and tray implementation
  exist; runtime testing is outstanding and global media keys are absent.
- **PortMaster:** packaging and launcher paths exist; validate audio, display,
  controls and screen-off playback on real hardware.
- **Android:** API 33 minimum/API 35 target; foreground media service,
  notification/media session, audio focus and unplug pause. Selected audio is
  copied to app-private storage. JNI is in-process; no desktop socket is used.
- **Buildroot/QEMU:** Buildroot 2025.02.1 x86_64 development image with
  framebuffer/evdev; not a general-purpose distribution.
- **Cardputer:** no board support or firmware target exists.

Known gaps at this snapshot:

- Windows, Android and PortMaster runtime behavior still needs real-device
  verification.
- The build-container change needs a full verification pass on real Debian 13
  and the configured Nix toolchains.
- Per-track mood overrides and mood journeys are not wired into the player.
- Arbitrary single-entry queue removal is absent; `TOP` is not a ranked list.
- FLAC CPU usage on Cortex-A35 is unmeasured.

Update these caveats only when new checks provide evidence. See
[TESTING.md](TESTING.md) for the device checklist and
[PROGRESS.md](PROGRESS.md) for the latest recorded results.

## Licensing

First-party code uses PolyForm Noncommercial 1.0.0. Vendored libraries and
fonts retain their own licenses; see [PINS.md](../third_party/PINS.md) and the
license directories under `third_party/`.
