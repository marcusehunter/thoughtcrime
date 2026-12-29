<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Architecture and current implementation

This document describes the repository as it exists on `main` at the
2026-12-29 documentation review. It is intended to describe implemented code,
not every feature proposed in the original project plan. For build commands and
per-target verification, see [BUILD.md](BUILD.md); for the dated test record,
see [PROGRESS.md](PROGRESS.md).

## Overview

Thoughtcrime is a local C11 music player with four small executables. Scanning
is an explicit preparation step; playback runs in a background daemon; the
player window is a separate client. The source music remains read-only.

| Program | Responsibility | Main inputs | Persistent output |
| --- | --- | --- | --- |
| `mom` — Ministry of Metadata | Recursively scans music, extracts tags and audio properties, estimates loudness/mood features, reuses unchanged entries and writes the library. | Music directory | `library-N.tclib`, `current` |
| `moth` — Ministry of Truth, Heightened | Decodes and plays tracks, manages queue/state/ratings/blocks, selects the next track and updates smart-shuffle history. | `.tclib`, `moth.conf`, `moods.conf` | `state`, `events.log` |
| `tpd` — Thought Police Department | Browses/searches the library and presents playback, time, mood and queue views. It sends control commands to `moth`. | `.tclib`, daemon protocol | No library or playback database |
| `prefd` | Reads and edits INI keys while retaining unrelated file text. | Existing INI file | Atomically replaced INI file |

`tpd` reads the library directly instead of asking the daemon to send track
metadata over IPC. The player model is separate from LVGL drawing code. The
protocol dispatcher and smart-shuffle module are portable C modules; operating
system transports live behind the platform interface.

## Source tree

| Path | Contents |
| --- | --- |
| `src/common/` | Version constants, text helpers, configuration parser, `.tclib` reader/writer and smart-shuffle algorithm. |
| `src/scan/` | Metadata/tag readers, decoder-backed scanning, mood analysis and incremental library publication. |
| `src/daemon/` | Audio decoders, ring buffer, miniaudio backend, playback engine, daemon state and command protocol. |
| `src/ui/` | LVGL theme/views, list/search model, daemon client, application actions and SDL2 event/render loop. |
| `src/settings/` | INI document editor and `prefd` CLI. |
| `src/platform/` | POSIX, Windows, Linux tray, Android JNI and framebuffer platform code. |
| `android/` | Android manifest, import/player activities, foreground playback service and JNI-facing Java wrapper. |
| `tests/` | Unit tests for platform, library, audio, protocol, smart shuffle, UI model/views, settings and app behavior. |
| `tools/` | `thoughtcrime-sim` and `thoughtcrime-bench`. |
| `packaging/`, `nix/`, `os/` | Release/container tooling, pinned cross toolchains, package formats and Buildroot/QEMU support. |
| `third_party/` | Vendored codecs, audio/UI libraries and embedded font data. |

The vendored dependency versions and licenses are listed in
[`third_party/PINS.md`](../third_party/PINS.md). Do not infer a dependency's
version from an upstream package manager; the repository pins its own source.

## Scan and library generation

`mom --scan <music-directory> [--out <state-directory>]` recursively walks
regular files in sorted path order. The currently recognised extensions are
`.flac`, `.mp3`, `.ogg`, `.oga`, `.opus` and `.wav` (case-insensitive). Unknown
extensions and unreadable or invalid files are skipped and counted in the
scan summary.

The scanner extracts the supported metadata and audio properties before
playback. It computes a 64-bit track identity from audio data while excluding
container/tag metadata where the format permits, so ordinary tag edits do not
change a track's identity. Incremental scans reuse prior metadata when a path,
file size and modification time match the previous generation. This is a fast
change detector, not a content-hash comparison of every unchanged file.

The scanner stores search strings in normalized lowercase/accent-folded form.
Missing fields are represented by empty/unknown metadata rather than by
rewriting the original file. For loudness it reads ReplayGain tags when
available; otherwise it measures integrated loudness with libebur128 and
stores gain/peak data relative to the project's -18 LUFS target. Opus
R128-relative gains are adjusted for the -23 LUFS reference and the Opus
header output gain.

Mood estimation is intentionally modest: the scanner derives energy from
integrated loudness and onset density, and brightness from high-frequency
energy and zero-crossing rate. It does not implement key recognition or a
full musical understanding model. The resulting values are stored as energy
and brightness coordinates in the range -1 to +1.

The library is a versioned binary `.tclib` file. Multi-byte fields are
serialized explicitly as little-endian values; readers validate offsets,
record counts, string references and total size before using them. See
[`LIBRARY_FORMAT.md`](LIBRARY_FORMAT.md) for the v1 byte layout.

Publication is generation-based and atomic:

1. Write `library-N.tclib.tmp` in the state directory.
2. Atomically rename it to `library-N.tclib`.
3. Write and atomically replace `current`, which contains the active filename.

Older generations are not overwritten, which also avoids replacing a mapped
file on Windows while a reader may still have it open.

## Playback and audio engine

`moth` owns the playback engine and uses the common decoder interface for
FLAC, MP3, WAV, Ogg Vorbis and Opus. The output path is miniaudio on desktop;
Android instead uses the native core with an Android `AudioTrack` sink. The
usual desktop defaults are 48,000 Hz, two output channels and a 1,000 ms ring
buffer. Configuration accepts an output rate from 8,000 to 384,000 Hz and a
ring duration from 50 to 10,000 ms.

The producer side decodes and resamples, applies the selected ReplayGain mode,
preamp and clipping prevention, and fills the ring buffer. It requests/opens
the next track five seconds before the current track ends. The render callback
only consumes buffered PCM, applies post-buffer volume and performs the short
fade required for skip/seek; it must not allocate or take locks. The engine
uses a 10 ms fade-out before a seek/flush. Track and album gain modes are
selectable, with track gain as the default.

The daemon's event loop waits on IPC, signals and optional tray activity; it
wakes periodically for audio production only while playback is active. A
single-instance lock protects each daemon state directory/socket. Desktop
clients use owner-only local IPC: a Unix-domain socket on POSIX systems and a
named pipe on Windows. Android does not use that socket protocol; its service
calls the native core in-process through JNI.

See [`API.md`](API.md) for the protocol commands and responses.

## Player interface

The desktop `tpd` interface uses LVGL 9.6.1 and SDL2. The SDL window defaults
to 960×600 and the interface has layouts for desktop and smaller handheld
screens, including 640×480 and 480×320. The renderer is software-based. The
four tabs are:

- **Library** — genre/artist/album navigation, track list, search and track
  actions.
- **Time** — twelve weekday/weekend four-hour blocks, learning/confidence
  status and top genre/artist/album/track summaries.
- **Mood** — energy/brightness pad, named points from `moods.conf`, Match/Lift,
  focus, rating and private-mode controls.
- **Queue** — current queued tracks and queue controls.

Keyboard, mouse and SDL game-controller input are implemented. A headless
screenshot mode can render a BMP without opening a physical display. The
current embedded font fallback covers the characters documented by the
project, but CJK glyph coverage is not present.

## Smart shuffle and learning data

Smart shuffle is implemented in `src/common/tc_smart.c` as a C11 module using caller-supplied time values and a seedable PRNG. It
maintains aggregate taste evidence at
genre, artist, album and sparse track levels, plus time and mood context.
Track-level context cells are allocated only when a track has relevant
history. A rolling vibe follows completed tracks and recedes when tracks are
skipped.

The time model contains six four-hour blocks on weekdays and six on weekends.
The listening day begins at 04:00 local time. Events can be split between the
two nearest block centres. Mood context uses four energy/brightness quadrants
plus a fifth "not set" bucket.

### Evidence model

Let `p = heard_ms / total_ms`. The current evidence weighting is:

| Event | Evidence value | Taste weight | Context weight |
| --- | ---: | ---: | ---: |
| Manually selected track | 1 | 2 | 1.5 |
| Track finished (at least 90% heard) | 1 | 1 | 1 |
| Late skip (75–90% heard) | 1 | 0.5 | 0.5 |
| Mid-track skip | `p` | 0.25 | 0.5 |
| Early skip (`p < 0.25`, or under 30 s and `p < 0.5`) | 0 | 0.25 | 1 |
| Pause, quit, decode error or output unplug | no evidence | 0 | 0 |

In-order album playback is down-weighted. Automatic repeat of the same track
and private-mode listening do not add learning evidence. Historical evidence
decays with a 180-day half-life. Ratings contribute a prior at the track taste
level; the hierarchy shrinks track estimates toward album, artist, genre and a
global prior of 0.6.

For a rated node, the smoothed taste estimate is

\[
\theta = \frac{S + 10R + 5\theta_{parent}}{N + 15},
\qquad R = \frac{stars - 1}{4}.
\]

Without a rating, the rating term is omitted:

\[
\theta = \frac{S + 5\theta_{parent}}{N + 5}.
\]

Time/mood fit compares success in the current context with the node's usual
success rate, shrinks the result toward the parent fit with strength 8, and
clamps the fit to 0.25–4. Sound match compares the track's estimated mood
coordinates with the current requested mood or learned vibe. Match/Lift
changes the target behavior; it does not rewrite track metadata.

The implemented candidate weight combines these terms:

\[
W = (\theta \cdot T \cdot M \cdot S_m)^{focus}
    \cdot F \cdot \frac{1}{\sqrt{A}} \cdot P_a,
\]

where `T` is time fit, `M` is mood fit, `S_m` is sound match, `F` is
freshness, `A` is the artist's catalogue track count and `P_a` is the recent
artist penalty. Freshness rises with time since the previous play and has a
small floor. An artist in the recent-artist window receives a 0.2 multiplier.
Focus defaults to 2.0 and is configurable from 0.5 to 5.0.

The selector excludes blocked tracks and a bounded recent-track window, then
uses weighted sampling. Ten percent of automatic selections are uniform
control picks; their early-skip rate is compared with smart picks. A time
block is labelled confident only after the required sample counts and a
positive z-score above 1.64; otherwise it remains in learning mode. The
`WHY` command reports the factors for the current smart pick, while `TOP`
returns the current block's summary. At present, `TOP` exposes one best item
per category rather than a ranked catalogue.

`events.log` is append-only. Learning state is reconstructed from it when the
daemon starts. The separate `state` file stores playback preferences and
mutable user state such as queue, ratings, blocks and mood. State writes are
atomic. Private mode suppresses learning records; it is not a filesystem
privacy or encryption feature.

## Configuration and persistence

Configuration files are optional UTF-8 INI files in the platform config
directory:

- `moth.conf` controls daemon/tray behavior, audio output and shuffle defaults.
- `moods.conf` defines up to 32 named energy/brightness points.
- If `moth.conf` is absent, `moth` can read the legacy `moart.conf` filename.

Missing files use built-in defaults. Invalid recognised values are reported
and skipped; unknown keys are ignored. `prefd` edits an existing INI file and
atomically saves it while retaining unrelated lines and comments. See
[`CONFIGURATION.md`](CONFIGURATION.md) for paths, accepted ranges and examples.

A mood entered through the player expires after two hours. A `BLOCK ... today`
entry expires at the next local 04:00 boundary; `never` blocks persist until
removed. The current queue API supports adding, clearing and listing entries;
there is no protocol operation for removing one arbitrary queue item.

## Platform integration and current limits

- **Linux desktop:** POSIX IPC, miniaudio output, SDL2/LVGL window and optional
  StatusNotifierItem tray integration. The tray requires a compatible host.
- **Windows:** platform code provides named-pipe IPC, Windows path/process
  integration and a tray implementation. Current evidence is cross-compilation,
  not runtime validation; global media-key handling is not implemented.
- **PortMaster:** packaging and launcher scripts bundle the port files and
  select architecture-specific executables. Real handheld audio, video,
  controls and screen-off operation still need testing.
- **Android:** API 33 minimum, API 35 target, foreground media-playback
  service, media session/notification, audio focus and noisy-output pause.
  Selected audio is copied to app-private storage and indexed there. JNI is
  in-process; this is not the desktop daemon/socket deployment model.
- **Development OS:** `os/` contains a Buildroot 2025.02.1 external tree and an
  x86_64 QEMU image path using framebuffer/evdev. This is a development image,
  not a general-purpose distribution.
- **Cardputer:** no board support or firmware target is implemented.

The following gaps are known at this snapshot: Windows/Android/PortMaster
runtime behavior has not been verified on real target hardware; the build
container change still needs a complete real-Debian/Nix-target verification
pass; per-track mood overrides and mood journeys are not wired into the player
workflow; arbitrary single-entry queue removal is absent; `TOP` is not a full
ranking list; and FLAC CPU usage on Cortex-A35 is unmeasured. Do not remove
these caveats without new evidence and an updated verification record.

## Licensing

First-party project code uses PolyForm Noncommercial 1.0.0. Vendored libraries
and embedded fonts retain their separate licenses as documented in
[`third_party/PINS.md`](../third_party/PINS.md), `third_party/licenses/` and
`third_party/licenses-exempt/`.
