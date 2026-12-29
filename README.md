<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime

Thoughtcrime is a local music player written primarily in ISO C11. Its design
separates library preparation, long-running playback and the graphical player
so the music can keep playing after the window closes. The current source tree
also contains an optional settings editor, an Android application path,
platform packaging and a small Buildroot-based development image.

The project is version `0.1.0`. Core code and automated tests are present, but
not every build target has been tested on its target operating system or real
hardware. Read [the current architecture and implementation status](docs/ARCHITECTURE.md)
and [verification notes](docs/PROGRESS.md) before treating a platform target as
production-ready.

## Programs

| Program | Role |
| --- | --- |
| `mom` — Ministry of Metadata | Scans music directories, reads tags and audio properties, and publishes a `.tclib` library. |
| `moth` — Ministry of Truth, Heightened | Background playback daemon. Owns decoding, the audio engine, playback state, queue, ratings, blocks and smart-shuffle learning. |
| `tpd` — Thought Police Department | LVGL player window. Reads the library directly and controls `moth` through the local protocol. |
| `prefd` | Optional command-line INI editor. |

On desktop systems, `tpd` starts a sibling `moth` process when no daemon is
already available. The daemon can continue running when the window exits. An
installed Linux package also supplies the `moth.service` systemd user unit.
Android uses a different process arrangement: a foreground playback service
calls the native core through JNI and sends PCM to Android's `AudioTrack`.

## What is implemented

The scanner recognises FLAC, MP3, Ogg Vorbis (`.ogg` and `.oga`), Opus and WAV.
It builds an incremental, versioned library index without modifying the source
music. The index includes metadata, search text, track identity, ReplayGain
information and a basic energy/brightness estimate. See the [library format](docs/LIBRARY_FORMAT.md).

The desktop audio engine decodes those formats, resamples to its configured
output rate, applies track or album ReplayGain, preamp and clipping prevention,
and uses a ring buffer with a pre-opened next track for gapless transitions.
The default output is 48 kHz stereo with a 1,000 ms ring buffer.

Playback supports queueing, ratings, temporary or permanent track/artist/genre
blocks, repeat modes, four shuffle modes and a learning-based smart shuffle.
The smart-shuffle history is stored separately from the user's music and can
be inspected through `WHY` and `TOP`. The player has Library, Time, Mood and
Queue tabs, keyboard/mouse/gamepad input, search, volume and seek controls.

These are implementation features, not a claim that every platform has been
validated. Known omissions and platform-specific limitations are recorded in
[ARCHITECTURE.md](docs/ARCHITECTURE.md), [BUILD.md](docs/BUILD.md) and
[TESTING.md](docs/TESTING.md).

## Build and run on Linux

Release and test builds use Bash and rootless Podman. The build script fetches
inputs first and compiles inside a Debian 13 + Nix container with networking
disabled. The initial dependency fetch needs network access. Start by listing
the targets and checking the host:

```sh
./build --list
./build doctor
./build debian --arch x86_64
```

The Debian target writes split packages to `dist/debian/x86_64/`:

- `thoughtcrime` contains `mom`, `moth`, `tpd`, the desktop entry, icon, user
  service and license notices.
- `prefd` contains the optional settings editor and its desktop entry.

Install the packages on a compatible Debian system (inspect the filenames
first):

```sh
sudo apt install ./dist/debian/x86_64/*.deb
```

Scan your music and open the player:

```sh
mom --scan "$HOME/Music"
tpd
```

`tpd` starts `moth` automatically if it cannot connect to an existing daemon.
Alternatively, start the installed user service before opening the player:

```sh
systemctl --user enable --now moth.service
tpd
```

Do not start a second daemon for the same state/socket directory. For a
manual session, run `moth` in one terminal and `tpd` in another. `mom --help`,
`moth --help`, `tpd --help` and `prefd --help` list the current command-line
options.

For host-native development, `./build deps` installs native prerequisites on
Debian 13, `./build raw` builds against host libraries, and `./build nix` uses
the pinned Nix development shell. Those modes are not substitutes for the
packaged, cross-platform build targets.

## Platform status

| Target | What the repository provides | Validation caveat |
| --- | --- | --- |
| Linux desktop | Debian and Arch packages, portable x86_64 binaries | Build/test results are recorded in `docs/BUILD.md`; a real Debian 13 run is still outstanding. |
| Windows | MinGW-built ZIPs for x86, x86_64 and ARM64 | Cross-compilation has been checked; Windows runtime behavior has not. |
| PortMaster | ARM, ARM64 and x86_64 port archives and launcher | Device audio, display, controller and screen-off behavior need hardware testing. |
| Android | APK build for four ABIs; minimum Android API 33 | Signing is manual; arm64 was built, but device playback/lifecycle checks remain open. |
| Development OS | Buildroot x86_64 kernel/root filesystem and QEMU launcher | A QEMU boot smoke test was completed; rebuild/runtime checks after the container change remain outstanding. |
| Cardputer | Design notes only | No firmware target is implemented. |

The `ubuntu`, `fedora`, `rhel` and `opensuse` entries shown by `./build --list`
are not yet ported. `./build all` runs the unit tests and the default Debian,
Arch, portable, Windows and PortMaster build set; it does not build Android,
the OS image, fuzz targets or benchmarks.

## Documentation

- [Architecture and current implementation](docs/ARCHITECTURE.md): components,
  data flow, audio engine, smart shuffle, platform differences and limitations.
- [Building](docs/BUILD.md): prerequisites, build targets, output layouts,
  package contents, reproducibility and cross-platform notes.
- [Configuration and usage](docs/CONFIGURATION.md): paths, everyday controls,
  INI settings, mood points and `prefd`.
- [Daemon API](docs/API.md): protocol framing, commands, events and daemon
  configuration.
- [Library format](docs/LIBRARY_FORMAT.md): `.tclib` v1 binary layout and
  atomic publication rules.
- [Testing](docs/TESTING.md): automated checks and device-validation checklist.
- [Progress](docs/PROGRESS.md): dated verification record and known open work.
- [Original design plan](docs/SPEC.md): retained historical planning notes;
  it is not the authority for current behavior.

## License

Original Thoughtcrime code is licensed under **PolyForm Noncommercial 1.0.0**.
This is a noncommercial source-available license, not an OSI-approved
open-source license. See [LICENSE.md](LICENSE.md) and [NOTICE](NOTICE).
Third-party libraries retain their own licenses; see
[`third_party/PINS.md`](third_party/PINS.md),
[`third_party/licenses/`](third_party/licenses/) and
[`third_party/licenses-exempt/`](third_party/licenses-exempt/).
