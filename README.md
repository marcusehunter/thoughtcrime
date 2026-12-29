<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime

A local music player built primarily in ISO C11. Scanning, background playback
and the player window run as separate components; closing the window does not
have to stop the music.

## Features

- **Library:** scans FLAC, MP3, Ogg Vorbis, Opus and WAV; indexes tags, search
  text, ReplayGain and basic mood estimates without modifying source files.
- **Playback:** background daemon, gapless transitions, queue, seek, volume,
  repeat and track/album ReplayGain.
- **Smart shuffle:** learns from listening history, ratings, time and mood;
  supports track, artist and genre blocks.
- **Player:** Library, Time, Mood and Queue tabs; search; keyboard, mouse and
  game-controller input.
- **Platforms:** Linux desktop, Windows, PortMaster and Android build paths,
  plus a Buildroot/QEMU development image. Hardware support varies; see below.

## Programs

- `mom` — scans music and creates the local `.tclib` library.
- `moth` — background playback daemon and smart-shuffle engine.
- `tpd` — graphical player and daemon client.
- `prefd` — optional command-line INI editor.

## Quick start (Debian Linux)

Build the Debian packages with rootless Podman:

```sh
./build doctor
./build debian --arch x86_64
```

Install the generated packages, then scan and launch:

```sh
sudo apt install ./dist/debian/x86_64/*.deb
mom --scan "$HOME/Music"
tpd
```

`tpd` starts `moth` when needed. Alternatively, start the installed user
service with `systemctl --user enable --now moth.service` before opening the
player. Do not start a second daemon for the same state directory.

Useful build commands:

- `./build --list` — targets and architectures.
- `./build test` — ASan/UBSan unit tests.
- `./build all` — tests and the default desktop build set.
- `./build raw` — host-native build; `./build nix` — pinned Nix shell.

The first container build fetches its inputs; compilation then runs offline in
a Debian 13 + Nix container. See [BUILD.md](docs/BUILD.md) for prerequisites,
outputs and target-specific commands.

## Platform status

- **Linux:** Debian, Ubuntu, Fedora, RHEL/AlmaLinux, openSUSE, Arch, AppImage
  and portable binaries (`glibc <= 2.30`). Fedora 41, AlmaLinux 9 and openSUSE
  Leap 15.6 RPMs are install/verify/run/remove tested in containers; `portable`
  and `arch` are built across `x86`, `x86_64`, `arm` and `arm64`.
- **Windows:** `x86`, `x86_64` and `arm64` cross-build paths; runtime testing
  remains.
- **PortMaster:** ARM only (`arm`, `arm64`); device checks and a real 640×480
  `screenshot.jpg` remain.
- **Android:** `x86`, `x86_64`, `arm` and `arm64` APK build paths, with optional
  automatic signing when keystore environment variables are set; device testing
  remains. Minimum Android version: API 33.
- **Buildroot/QEMU:** `x86_64` development image; not a general-purpose OS.
- **Cardputer:** planned only; no firmware target is implemented.

`./build all` does not build Android, the OS image, fuzzing or benchmarks.

## Documentation

- [Maintaining & building](docs/MAINTAINING.md) — environment variables,
  target builds, RPM/cross-arch verification, Android signing and maintenance.
- [Architecture](docs/ARCHITECTURE.md) — components, data flow and known limits.
- [Build](docs/BUILD.md) — toolchains, packages, reproducibility and platforms.
- [Configuration](docs/CONFIGURATION.md) — paths, controls and INI settings.
- [Daemon API](docs/API.md) — local protocol, commands and events.
- [Library format](docs/LIBRARY_FORMAT.md) — `.tclib` binary format.
- [Testing](docs/TESTING.md) — automated checks and device checklist.
- [Progress](docs/PROGRESS.md) — dated verification record and open work.
- [Original design plan](docs/SPEC.md) — historical planning notes, not a
  description of every currently implemented feature.

## License

First-party code is licensed under **PolyForm Noncommercial 1.0.0** (source
available, noncommercial use). See [LICENSE.md](LICENSE.md) and [NOTICE](NOTICE).
Third-party code and embedded fonts retain their own licenses; see
[third_party/PINS.md](third_party/PINS.md) and the license directories under
`third_party/`.
