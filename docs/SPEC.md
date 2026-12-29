# Thoughtcrime: design and Antigravity plans

27 Dec 2026 · @Markie

## Naming update

The current executable names are `mom` (Ministry of Metadata), `moth`
(Ministry of Truth, Heightened), `tpd`, and `prefd` (settings editor).
Historical names in the original plan below refer to these programs.
The daemon reads an existing `moart.conf` when `moth.conf` is absent.
Stop the old daemon before starting the renamed one and rename the old
systemd user unit and configuration as appropriate. The socket and lock
names have changed to `moth.sock` and `moth.lock`.

## Changes since this plan

These override the text below.

- All container targets use one image, Debian 13 with Nix, instead of one
  container per distribution. Arch packages are made with Debian's `makepkg`.
  Portable and PortMaster builds use `zig cc` against glibc 2.30 instead of a
  Debian 11 snapshot.
- The embedded fonts' licences are in `third_party/licenses-exempt/` and are
  exempt from PolyForm.
- The player starts the daemon when needed. The daemon runs detached, has a
  tray icon, and stops when the player or the user asks it to.

## How to use this

Save this document in the project as the spec, then give Antigravity the one prompt at the end. The music player is called **Thoughtcrime**.

1. Export this document as Markdown and save it in an empty project as `docs/SPEC.md`.
2. Paste the block under “The prompt” into Antigravity.
3. Check each stage’s plan, reply “go”, and check the results before the next one.
4. In a new conversation, paste the same prompt. It resumes from `docs/PROGRESS.md`.

Four decisions shape everything else:

| Decision | Why |
| --- | --- |
| Three core programs: `recdep` (ahead of time), `moart` (always running), `tpd` (screen) | Slow work happens once; closing the screen need not stop the music |
| `tpd` reads the library file directly | Large song lists never travel between programs |
| Settings editor `thoughtcrime-settings` is a separate, optional install | Text files come first, and the player stays uncluttered |
| Everything is C except a thin Java layer on Android | Android needs it for background playback and media controls |

## Names and license

| Program | Name | Role |
| --- | --- | --- |
| `moart` | Ministry of Acoustic Reasoning Truth (MoART) | Background daemon |
| `tpd` | Thought Police Department (TPD) | Player window |
| `recdep` | Records Department | Library scanner |
| `thoughtcrime-settings` | Thoughtcrime Settings | Optional settings editor |

Thoughtcrime is licensed under [PolyForm Noncommercial 1.0.0](https://polyformproject.org/licenses/noncommercial/1.0.0). Others may use, change and share it for noncommercial purposes. It is source-available, not open source, so catalogues that require open-source licenses, such as F-Droid, will not take it. Third-party libraries keep their own licenses.

## Architecture

The daemon only decodes, chooses and remembers. Tag reading, loudness scanning and mood analysis all happen beforehand in `recdep`.

![Diagram: Slow work happens once; only MoART keeps running (Thoughtcrime architecture · programs and files)](images/chart-615e715945f28fc3.png)

+ Music folders · never modified
+ recdep · runs ahead of time
+ Library file · compact, memory-mapped
+ Text config · moart.conf, moods.conf
+ MoART (highlighted) · plays, chooses, learns
+ TPD · can be closed
+ Settings editor · optional install
+ History and state · events.log, state
+ Speakers
+ Music folders → recdep
+ recdep → Library file
+ Library file → MoART
+ Library file → TPD: reads
+ Text config → MoART
+ TPD ↔ MoART: commands · events
+ Settings editor → Text config
+ MoART → History and state
+ MoART → Speakers

| Part | Job | Reads | Writes |
| --- | --- | --- | --- |
| `recdep` | Tags, ReplayGain, mood features, search text | Music folders, `recdep.conf` | `library-N.tclib`, `current` |
| `moart` | Decode, output, queue, shuffle, learning | Library, `moart.conf`, `moods.conf` | `events.log`, `state`, `stats` |
| `tpd` | Library browsing, search, controls, time and mood views | Library | Nothing; sends commands to `moart` |
| `thoughtcrime-settings` (optional) | Edits the text files | Config files | Config files, then `RELOAD` |

### Rules that keep it light

- `moart` never parses tags. It memory-maps a compact binary library.
- No database. `events.log` is an append-only record, and `stats` is a cache rebuilt from it.
- The scanner publishes a new numbered library file, then updates `current`. This also works on Windows, where a mapped file cannot be replaced.
- Player changes such as volume, shuffle and repeat go in `state`. Your config files are never overwritten by the player.
- Music files are never modified.

### Talking to the daemon

The protocol is UTF-8 text, one command per line, fields separated by tabs. It runs over a Unix socket (Linux, PortMaster, Android) or a named pipe (Windows). You can test it by hand, and every command and event is documented in `docs/API.md`.

### Libraries

| Need | Choice |
| --- | --- |
| Interface | LVGL, latest stable 9.x, pinned ([9.5.0](https://lvgl.io/docs/open/CHANGELOG.mdx) or newer) |
| Window and input | SDL2 on all four platforms |
| Audio output | miniaudio |
| Decoders | dr\_flac, dr\_mp3, dr\_wav, libvorbisfile, opusfile; libebur128 for loudness scanning |
| Build | CMake and C11, run by ./build |

### Targets to measure

These are goals for Antigravity to test against, not promised results.

| Measure | Target with 10,000 tracks |
| --- | --- |
| `moart` private memory | 8 MB or less |
| `moart` CPU during FLAC playback | 3% or less of one Cortex-A35 core |
| `tpd` private memory | 24 MB or less |
| `tpd` CPU when nothing changes | Close to 0% |
| Search response | Under 30 ms |

### Platform catches

- **Android:** background playback needs a foreground service, media session and audio focus, so a small Java file is unavoidable. The scanner runs inside the app.
- **PortMaster:** ports [bundle their own unusual libraries](https://github.com/PortsMaster/PortMaster-New) and leave the system’s alone. Thoughtcrime starts `moart` on launch and stops it on exit.
- **Full OS later:** the stub is a Buildroot Linux image that boots into `moart` and `tpd`. It is not a new kernel.

## The listening algorithm

Every track gets a weight from four things: how much you like it, how well it suits this moment, how recently it played, and how big its artist’s catalogue is.

### What counts as evidence

`p` is the fraction of the track heard. Taste weight feeds long-term liking; context weight feeds the timeboard and moodboard.

| What happened | Value | Taste weight | Context weight |
| --- | --- | --- | --- |
| Picked by hand | 1 | 2 | 1.5 |
| Finished (p ≥ 0.9) | 1 | 1 | 1 |
| Skipped late (0.75 ≤ p < 0.9) | 1 | 0.5 | 0.5 |
| Skipped midway | p | 0.25 | 0.5 |
| Skipped early (p < 0.25, or under 30 s and p < 0.5) | 0 | 0.25 | 1 |
| Pause, quit, error, device unplugged | none | 0 | 0 |

In-order album play counts at half weight. Automatic repeats of one track count nothing. Private mode records nothing. Old evidence halves every 180 days.

### Taste

Each level borrows from the level above: track from album, album from artist, artist from genre, genre from everything. `S` is the weighted sum of values, `N` the sum of weights, `R` your rating as 0 to 1 (stars minus 1, divided by 4).

```latex
\theta_{node} = \frac{S + 10R + 5\,\theta_{parent}}{N + 10 + 5}
```

Without a rating, drop both `10R` and `10`. The level above everything is fixed at 0.6.

### Time and mood fit

- **Time:** six 4-hour blocks, for weekdays and weekends. A day starts at 04:00. An event is split between the two nearest block centres.
- **Mood:** a pad with energy and brightness axes, giving four quadrants plus “not set”. Words such as Jolly or Sad are named points on it.
- **Fit:** a node’s success rate in this time block or quadrant, divided by its usual rate. It is shrunk toward the parent’s fit with strength 8, then limited to 0.25–4. Song-level cells are stored only once they have data.
- **Sound match:** `recdep` estimates each track’s position on the pad. `moart` favours tracks near the current vibe, which drifts toward what you finish and away from what you skip.
- **Match or lift:** a switch that either keeps to your mood or aims brighter.

The scanner’s mood estimate is rough. `moods.conf` or a right-click tag overrides it for any genre, album or song.

### The pick

```latex
weight = (\theta \times timefit \times moodfit)^{focus} \times freshness \times \frac{1}{\sqrt{artisttracks}}
```

1. About 5 seconds before a track ends, choose the next one.
2. Leave out blocked tracks and recently played ones (up to 50, never more than a quarter of the library).
3. With probability 0.1, pick uniformly at random and mark it as a **control** pick.
4. Otherwise, sample by weight. `focus` defaults to 2; freshness is `1 - exp(-days/3)`, with a floor of 0.02.
5. Cut the weight to a fifth if the artist played in the last three tracks.
6. On a skip or mood change, throw away the prepared track and choose again.

### When it may claim to know you

For each time block, compare early-skip rates of smart and control picks over 90 days. The block is marked **confident** after at least 100 smart and 20 control picks, when smart picks are skipped less by more than 1.64 standard errors. Until then it says **learning**. Random picks continue afterwards, so the claim keeps being tested.

### Extra ideas worth including

- **Why this song:** show the factors behind each pick in plain words.
- **Mood journey:** move gradually from one point on the pad to another over 30 minutes.
- **Not today:** block a song, artist or genre until tomorrow without harming its score.
- **Private mode:** guests can play music without changing what Thoughtcrime thinks of you.

## Interface design

One window, four tabs, and the transport bar always visible. It should feel like a dark NeXTSTEP program: square, bevelled, dense and calm.

```text
+---------------------------------------------------------------+
| [Library] [Time] [Mood] [Queue]      Search: [______________] |
+-------------------+---------------------+---------------------+
| Genre             | Artist              | Album               |
+-------------------+---------------------+---------------------+
| #   Title                 Artist          Time     Rating     |
|                                                               |
+---------------------------------------------------------------+
| [|<] [>] [>|]   Title - Artist    0:42 ====------ 3:51   Vol  |
| Shuffle: Smart   Repeat: All   Mood: calm, bright    [Why?]   |
+---------------------------------------------------------------+
```

- **Library:** click a column to filter the next, like a simpler Quod Libet. Double-click plays. Right-click offers queue, rate, mood, not today and never.
- **Search:** filters as you type; every word must match title, artist, album or genre.
- **Time:** a grid of the 12 time blocks. Open one to see its top genres, albums, artists and songs, plus learning or confident.
- **Mood:** the two-axis pad with named points. Below it, what you tend to play in that quadrant.
- **Handheld (640×480 and smaller):** one column at a time. L1/R1 change tabs, A opens or plays, B goes back, X queues, Y rates, Start pauses, Select opens the mood pad.

### Look

The colours are a starting point for a Jet Blue feel. Attach a screenshot of the Redmond97 SE theme you mean, and tell Antigravity to match it.

| Role | Colour |
| --- | --- |
| Window | `#15181E` |
| Panel / raised control | `#222731` / `#2B313D` |
| Bevel light / shadow | `#4B5567` / `#07090C` |
| Text / muted text | `#DDE3EE` / `#8A94A6` |
| Selection and title gradient | `#2F66C8` to `#1B3F86` |

Bevels are 1 px: light on top and left, dark on bottom and right, swapped when pressed. Animation is limited to short press and tab feedback, and can be switched off.

## Build system

One command, `./build`, opens a menu of targets, formats and architectures. The computer running it needs only Bash and rootless Podman.

Nix does not build every package. Its Linux programs expect libraries under `/nix/store`, so they would not install cleanly on other distributions. `./build` therefore uses a pinned Nix container for cross-builds, and each distribution’s own container for its packages.

| Target | Output | Built in | x86 | x86-64 | ARM | ARM64 |
| --- | --- | --- | --- | --- | --- | --- |
| Debian | `.deb` | Debian (12 for x86) | Yes | Yes | Yes | Yes |
| Ubuntu | `.deb` | Ubuntu | No | Yes | Yes | Yes |
| Fedora | `.rpm` | Fedora | No | Yes | No | Yes |
| RHEL and rebuilds | `.rpm` | AlmaLinux | No | Yes | No | Yes |
| openSUSE | `.rpm` | openSUSE | Best effort | Yes | Best effort | Yes |
| Arch | AUR `PKGBUILD`, `.pkg.tar.zst` | Arch and its ports | Best effort | Yes | Best effort | Yes |
| Portable | AppImage, raw programs | Debian 11 snapshot | Yes | Yes | Yes | Yes |
| PortMaster | Port `.zip` | Debian 11 snapshot | No | Optional | Yes | Yes |
| Windows | `.zip` with `.exe` | Nix (cross-compiled) | Yes | Yes | No | Yes |
| Android | `.apk` | Nix | Yes | Yes | Yes | Yes |
| Cardputer | Firmware `.bin` | Nix | ESP32-S3 only |  |  |  |

- **Old base for portable builds:** PortMaster porters [build on an older system](https://jantrueno.github.io/PortMaster-Wiki/contribute/porting/build-environments) to avoid newer glibc requirements. The build fails if a program needs more than glibc 2.30.
- **Other architectures:** distribution containers run them through QEMU, which is slow but simple.
- **Isolation:** dependencies are downloaded first, then code is compiled with networking off.
- **Output:** `dist/<target>/<arch>/`, with checksums and a log.
- **Your decisions:** accepting the Android SDK license, signing and publishing stay manual.

Every build is self-contained: third-party libraries are linked in from pinned source, so users install none. Only operating system parts, such as the C library and audio and display drivers, stay outside.

## Cardputer port

The Cardputer can run Thoughtcrime as a cut-down firmware, not as the desktop programs. The [Cardputer-Adv uses an ESP32-S3FN8](https://docs.m5stack.com/en/core/Cardputer-Adv) with 8 MB flash, a 240×135 screen and a microSD slot. That chip has no extra PSRAM, so memory decides everything.

| Area | Desktop | Cardputer |
| --- | --- | --- |
| Programs | `moart` and `tpd` | One firmware with two tasks |
| Protocol | Socket or pipe | Same commands through an in-memory queue |
| Library | Memory-mapped | Built on a computer by `recdep`, read from microSD in pieces |
| Interface | SDL2, several columns | LVGL on the built-in screen, one column |
| Audio | miniaudio | I2S, with a driver for each variant |
| Formats | All | MP3, WAV and FLAC first; Opus and Vorbis only if they fit |
| Gapless buffer | 1 s | 250 ms by default; 1 s of CD audio is about 176 KB |

- **Variants:** Cardputer and v1.1 share an NS4168 audio amplifier. The Adv has an ES8311 codec and a headphone jack.
- **Clock:** the listed hardware has no battery-backed clock. Set the time over Wi-Fi or by hand. Until then, time fit stays neutral and the timeboard does not learn.

## The prompt

This one prompt drives the whole build, one stage at a time. [`/plan` makes Antigravity wait](https://www.bespokeprompting.com/guides/spec-driven-development-antigravity) before it starts. No `AGENTS.md` is needed up front: Antigravity writes it after stage 4, from what it has built.

```text
/plan Build Thoughtcrime, the music player specified in docs/SPEC.md.
Read the whole spec once, at the start; later, only what the stage needs. It is the source of truth: if something is
unclear or looks wrong, ask. Do not silently change behaviour.

HOW TO WORK
- Do the stages below in order. Before each one, show me a short plan and
  wait for "go". Do only that stage.
- End each stage by running its checks, summarising the results, committing, and
  updating docs/PROGRESS.md.
- If docs/PROGRESS.md exists, resume from it instead of starting over.
  Read its top section and latest log entries first.
- Say what you could not test. Never claim a platform works if you did not
  build and run it.
- Do not create AGENTS.md until stage 4 is finished.

PROGRESS.md: RECORD OUR CONVERSATION
- Update it after any exchange that changes something, not only when a stage
  ends: a conversation can stop at any moment.
- Top, kept current: stage, done, next, open problems, and "Changes to the
  spec" that I asked for (these override SPEC.md).
- Below, a dated log, newest last: what I asked or answered, what you
  decided and why, and what failed. A few lines per entry, in your words, not
  a transcript. Never record passwords or keys.

SAVE TOKENS
- Search first, then open only the lines you need.
- Edit with small diffs; do not rewrite or reprint whole files.
- Keep plans, reports and PROGRESS.md short. No narration or recaps.
- Filter build and test output to failures and totals.
- Never save tokens by skipping a test, a check or a needed question.

RULES FOR EVERY STAGE
- C11, no C++. The only Java is the thin Android layer.
- Libraries: start with LVGL, SDL2, miniaudio, dr_libs, libogg, libvorbis,
  opus, opusfile and libebur128 (ESP-IDF on Cardputer). You may use others
  if all of these hold:
  * it fits "Targets to measure": show its size, memory and CPU cost;
  * its license allows shipping it inside our program (such as MIT, BSD,
    zlib, Apache-2.0 or public domain);
  * it is built from pinned source and linked in, so the program stays
    self-contained.
  Name each new one in the stage plan, with its license and cost.
- Self-contained means the user installs no third-party library. Only OS
  parts (C library, audio and display drivers, system APIs) stay outside.
- Names: moart (Ministry of Acoustic Reasoning Truth, the daemon), tpd
  (Thought Police Department, the window), recdep (the scanner),
  thoughtcrime-settings.
- License: PolyForm Noncommercial 1.0.0. Download the official text from
  https://polyformproject.org/licenses/noncommercial/1.0.0.txt and save it
  unchanged as LICENSE.md; never write it from memory. SPDX header in every
  file we write. Third-party code keeps its own license and is
  exempt from PolyForm; say so in NOTICE and README. Put license texts in
  third_party/licenses/. If a library with stricter terms (such as LGPL or
  MPL) is clearly the better fit, ask me first. Then put its license in
  third_party/licenses-exempt/, state that it is exempt from PolyForm, and
  meet its conditions (for LGPL, ship what a user needs to relink, and tell
  me about any conflict with the noncommercial terms). Never link GPL or
  AGPL code: a folder or a note cannot make it compatible.
- Light: no polling, no allocation or locks in the audio callback, no tag
  parsing or audio analysis in moart or tpd, no LVGL object per track.
- Never modify my music. Treat tags, config and socket input as untrusted.
  Write state files atomically.
- OS differences live only in src/platform/. Library, shuffle and protocol
  code must also fit the Cardputer: assume no memory mapping, separate
  processes or large heap.
- Every module gets a contract header and tests; debug builds use ASan and
  UBSan. Protocol, format and config changes update docs/ in the same change.
- ./build is the only way to make release files, and a port is done only
  when its target works. Never accept licenses, sign, flash or publish for me.

CODE
- In order: correct and reliable, readable and maintainable, then small.
- Write the least code that meets the spec: no speculative features,
  options, layers or wrappers, and no dead code. Prefer plain loops and
  tables to clever abstractions. No code golf; comments and tests do not
  count against size.
- Proven techniques over new ones.
- ISO C11, built with -std=c11 -pedantic -Wall -Wextra -Werror (our code).
  POSIX.1-2008 and OS APIs only in src/platform/. No compiler extensions
  elsewhere. No undefined behaviour, and no reliance on struct layout, byte
  order, char signedness or directory order.
- Check every call that can fail. Give every buffer a checked limit.

REPRODUCIBLE BUILDS
- The same commit and pinned inputs should give the same bytes on any
  machine: set SOURCE_DATE_EPOCH, remap build paths, sort file lists, embed
  no timestamps or host names.
- Verify by building twice in different directories and comparing hashes.
  Report any package format that cannot match, and why.

STAGE 0: skeleton and build system
Layout: src/{common,scan,daemon,ui,settings,platform}, tests/, docs/,
third_party/, packaging/, os/. Define the platform interface. Add empty
recdep, moart and tpd, a test runner, third_party/licenses/, and NOTICE
with "Required Notice: Copyright 2026 <name>" (ask me for the name).
Build ./build as in "Build system": a menu, plus
./build <target> [--arch x86|x86_64|arm|arm64|all], all, --list, doctor.
Use a pinned Nix container (flake.lock, persistent store, nixpkgs-esp-dev,
llvm-mingw for Windows ARM64) and pinned distro containers. Fetch first,
then compile with --network none. For Arch, write PKGBUILD and .SRCINFO and
build a package. Ship thoughtcrime and thoughtcrime-settings separately,
with licenses, desktop entry, icon and a systemd user unit. Output goes to
dist/<target>/<arch>/ with checksums and a log. Unsupported or unported
targets say so. Fail portable builds needing glibc newer than 2.30.
Check: --list matches the spec; Linux x86_64 and arm64 outputs install and
start in fresh containers; a second run reuses caches; docs/BUILD.md exists.

STAGE 1: recdep and the library
Write docs/LIBRARY_FORMAT.md first: versioned header, little-endian fixed
records for genre, artist, album and track, string table, lowercase
accent-folded search text. Read FLAC, MP3, Ogg Vorbis, Opus and WAV tags;
missing means "Unknown"; group by album artist. Track ID is a 64-bit hash of
the audio data without tags. ReplayGain: use tags, else measure EBU R128,
store gain to -18 LUFS and peak, never write tags. Opus R128 tags are
relative to -23 LUFS; also apply the header output gain. Estimate mood
(energy, brightness, -1..1) from loudness, tempo, onsets, spectrum and key.
Skip unchanged files. Publish library-N.tclib, then "current".
Check: tests for every format, broken tags, rename, rescan, corrupt file.

STAGE 2: audio engine
Decoders behind one interface; miniaudio output at a fixed rate, resampling
as needed. Gapless with a 1000 ms ring buffer; open the next track 5 s early;
trim MP3 delay and padding, Opus pre-skip and end, Vorbis end. ReplayGain
track (default), album or off, preamp, clip prevention. Volume after the
buffer; fade 10 ms and flush on skip or seek.
Check: a split sine wave joins with no added or lost samples (state the
tolerance for lossy formats); 30 minutes with no underrun.

STAGE 3: moart
Write docs/API.md first. UTF-8 lines, tab-separated, version handshake,
"OK" or "ERR code message", lists end with ".", events start with "EV".
HELLO STATUS SUBSCRIBE PLAY PAUSE TOGGLE STOP NEXT PREV SEEK VOLUME SHUFFLE
(off|album|plain|smart) REPEAT (off|one|all) QUEUE RATE BLOCK UNBLOCK MOOD
LIFT FOCUS PRIVATE TOP WHY RELOAD QUIT. Owner-only Unix socket, named pipe
on Windows, one instance. moart.conf and moods.conf: documented INI that
works when absent; report bad lines. Persist player state in "state".
Check: a script drives every command, malformed input cannot crash it,
several clients work, restart restores state.

STAGE 4: smart shuffle
Implement "The listening algorithm" exactly, as a pure module with injected
clock and seed. events.log holds time, track, source (smart, control,
manual, queue, order), heard and total time, end reason, mood and vibe;
stats rebuild from it. Sparse track context cells. WHY returns the factors.
Add tools/thoughtcrime-sim with listeners whose taste varies by time and
mood.
Check: tests for every signal and formula; over 20 seeds smart picks are
skipped less than control; a taste change is relearned; report how often a
listener with no preferences is wrongly marked confident; time one pick
from 50,000 tracks.
Then write AGENTS.md from what is really in the repo: build and test
commands, layout, these rules, and mistakes to avoid. Keep it under 24,000
bytes, show it to me before saving, and keep it current from then on.

STAGE 5: tpd
LVGL on SDL2 as in "Interface design", titled "Thoughtcrime". One theme
file; custom-draw the two-tone bevels. Transport, library columns, track
list, search, queue, context menu, Why panel. Map the library read-only, use
the protocol for the rest, start moart if needed. Mouse, touch, keyboard and
gamepad; desktop, 640x480 and 480x320 layouts; wide Unicode font.
Check: screenshots of all sizes; 50,000 tracks scroll smoothly; everything
works without a mouse; measure memory and CPU.

STAGE 6: time, mood and ratings
Time tab with 12 blocks and their top genres, artists, albums and tracks,
sample size, learning or confident. Mood pad, named points, Match/Lift, mood
journey, per-item override, 2 hour expiry. Stars, focus slider, private mode.
Check: views match TOP output, empty history reads well, gamepad works.

STAGE 7: thoughtcrime-settings
Optional package editing moart.conf, recdep.conf and moods.conf, keeping
comments and unknown keys, then RELOAD or rescan. tpd shows Settings only if
installed. Volume, shuffle and repeat stay in the player.
Check: load and save changes nothing; bad values are refused with a reason.

STAGE 8: Windows and PortMaster
Windows: named pipe, Unicode paths, media keys, zip. PortMaster: follow
https://portmaster.games/packaging.html, bundle unusual libraries, launch
script starts and stops moart, button mapping, screen-off play, scan progress.
Check: both ./build targets work; list the hardware tests for me.

STAGE 9: Android
NDK build; daemon core in a foreground service with media session,
notification, audio focus and unplug pause; audio permission only; scan in
the app; app-private socket.
Check: APKs build; list phone tests, including screen off and window closed.

STAGE 10: OS stub and hardening
os/: a Buildroot tree booting Linux into moart and tpd (DRM or framebuffer,
evdev, ALSA) with a QEMU target. Fuzz tag readers, library loader, config
and protocol. Measure "Targets to measure" and report misses. Finish docs.
Check: fuzzers clean for an agreed time; every package ships its licenses;
a new user can build from the docs.

STAGE 11 (optional, ask first): Cardputer
Follow "Cardputer port", in ESP-IDF C without the Arduino libraries. First a
prototype playing MP3 and FLAC from microSD with LVGL on screen, and a
measured memory report; stop for approval. Then boards for Cardputer, v1.1
and Adv from M5Stack schematics, recdep --target cardputer, and a flashable
.bin from ./build cardputer. Flashing is a separate command that I run.
Check: firmware builds for each board; list the hardware tests.
```
