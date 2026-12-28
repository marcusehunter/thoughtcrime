<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Building Thoughtcrime

All release and verification builds run inside **rootless Podman** so the host
system needs only Bash and Podman. Dependencies are fetched first, then
compilation runs with `--network none`.

## Quick start

```sh
./build                  # interactive menu
./build --list           # list targets, formats, and architectures
./build doctor           # check Podman, caches, and host capabilities
./build debian --arch x86_64
./build arch --arch x86_64
./build portable --arch x86_64
./build windows --arch x86_64
./build portmaster --arch arm64
TC_ANDROID_SDK=/path/to/sdk ./build android --arch arm64
./build fuzz            # 60-second parser fuzz run
./build measure         # 10,000-track search benchmark
./build os --arch x86_64
./build all              # build all supported/ported targets
```

Outputs are written to `dist/<target>/<arch>/` along with `SHA256SUMS` and
`build.log`.

## Targets

| Target | Output | Container | Supported architectures | Status |
| --- | --- | --- | --- | --- |
| `debian` | `.deb` (split) | Debian 12 | `x86`, `x86_64`, `arm`, `arm64` | Stage 0: `x86_64`, `arm64` |
| `ubuntu` | `.deb` (split) | Ubuntu 24.04 | `x86_64`, `arm`, `arm64` | Deferred / unported |
| `fedora` | `.rpm` (split) | Fedora | `x86_64`, `arm64` | Deferred / unported |
| `rhel` | `.rpm` (split) | AlmaLinux | `x86_64`, `arm64` | Deferred / unported |
| `opensuse` | `.rpm` (split) | openSUSE | `x86`*, `x86_64`, `arm`*, `arm64` | Deferred / unported |
| `arch` | `PKGBUILD`, `.SRCINFO`, `.pkg.tar.zst` | Arch Linux | `x86`*, `x86_64`, `arm`*, `arm64` | Stage 0: `x86_64` |
| `portable` | AppImage, raw binaries | Debian 11 snapshot | `x86`, `x86_64`, `arm`, `arm64` | Stage 0: `x86_64` (raw + glibc ≤ 2.30 check) |
| `portmaster` | Port `.zip` | Debian 11 snapshot | `x86_64`*, `arm`, `arm64` | Stage 8 |
| `windows` | `.zip` with `.exe` | Nix (MinGW GCC) | `x86`, `x86_64`, `arm64` | Stage 8, x86_64 built |
| `android` | unsigned `.apk` | Nix + user SDK/NDK | `x86`, `x86_64`, `arm`, `arm64` | Stage 9, arm64 assembled |
| `cardputer` | Firmware `.bin` | Nix (`nixpkgs-esp-dev`) | `esp32s3` | Stage 11 (optional) |
| `os` | Kernel and root filesystem | Buildroot | `x86_64` | Stage 10, QEMU |

\* Best effort / optional.

## Packages

Each Linux package target splits Thoughtcrime into two packages:

- `thoughtcrime`: `mom`, `moth`, `tpd`, desktop entry, icon, systemd user
  unit (`moth.service`), `LICENSE.md`, `NOTICE`, and `third_party/licenses/`.
- `prefd`: `prefd`, desktop entry,
  `LICENSE.md`, and `NOTICE`.

## Reproducible builds

Builds set `SOURCE_DATE_EPOCH`, pass `-ffile-prefix-map` / `-fdebug-prefix-map`
to remap build paths, sort source file lists, and normalize archive timestamps
and ownership (`--mtime`, `--owner=0`, `--group=0`, `--numeric-owner`).

To verify reproducibility, build twice from different directories with the same
`SOURCE_DATE_EPOCH` and compare `dist/<target>/<arch>/SHA256SUMS`. Any format
that embeds non-deterministic metadata is reported here.

## Offline compilation and caches

- Persistent container images are reused by Podman.
- Nix cross-builds use a persistent Podman volume (`thoughtcrime-nix-store`)
  and the pinned nixpkgs revision in `packaging/windows/flake.nix`.
- `./build` fetches base images/inputs first, then compiles inside
  `podman run --network none`.

## Portable glibc check

`portable` builds inspect dynamic ELF binaries with `readelf -V` and fail if
any required `GLIBC_*` symbol version is newer than `2.30`.

## Running unit tests

```sh
./build test
```

Runs CMake + CTest with `-fsanitize=address,undefined` inside a Podman
container with `--network none`.

## Stage 8 verification

Windows builds use Nix MinGW-w64 cross shells. The ARM64 shell selects UCRT.
Fetching runs before the network-disabled build. The MinGW build disables
Opus's stack-protector and fortify options to avoid linking GCC's
GPL-licensed libssp. The archive check rejects unexpected runtime DLLs.
PortMaster builds run a native Debian image for each
architecture. Foreign images require working binfmt emulation.

The PortMaster package is a draft. The PortMaster submission guide requires a
640×480 screenshot, which still needs to be captured from a working build.
See the [packaging guide](https://portmaster.games/contribute/porting/packaging/).

After building, check on Windows that Unicode music and config paths work,
multiple clients can connect, and focused-window media keys reach moth. Global
media-key handling has not been implemented. On handheld hardware, check KMS
display and controller input, scan progress in the launch log, audio with the
screen off, and clean exit. The daemon is connected to the audio engine.
Hardware playback and screen-off checks remain open.

## Android

Install and license the Android SDK yourself before building. The build
expects platform 35, build-tools 35.0.0 and NDK 27.2.12479018. The SDK is
mounted read-only in the build container. No license is accepted by the build.

```sh
TC_ANDROID_SDK=/path/to/Android/Sdk ./build android --arch arm64
```

The output is an unsigned APK in `dist/android/<arch>/`. Signing and device
installation remain manual. Builds target Android 13 or newer.

The file picker grants access to selected audio only. Import copies selected
files into app-private storage and indexes those copies. The original files are
never changed. Android requires the foreground-service and media-playback
permissions for background playback. No broad storage permission is requested.

Verify on a device that playback continues with the screen off and the window
closed. Check media controls, audio focus loss, headphone unplug, import,
reindexing, and each target ABI. Smart shuffle, repeat, queue behavior, and
metadata also need end-to-end device checks. See [Testing](TESTING.md) for the
verification status and checklist.

Android lifecycle reference
[foreground service types](https://developer.android.com/develop/background-work/services/fgs/service-types#media-playback)
and [background playback](https://developer.android.com/media/media3/session/background-playback).

## System image

`./build os --arch x86_64` fetches the pinned Buildroot release and its
sources, then compiles with networking disabled. The download and build
caches are named Podman volumes. The first build includes a complete
cross-toolchain and can take considerable time and disk space.

The output is `dist/os/x86_64/bzImage` and `rootfs.ext2`. Run
`os/run-qemu.sh` with QEMU installed to boot the development image. The
disk uses a temporary snapshot. The serial console is available in the
terminal. The player uses the Linux framebuffer and evdev with a virtio GPU.
Audio output depends on the host QEMU audio backend. The image has a
development console and is intended for local testing.

Buildroot is pinned to 2025.02.1 and its archive is SHA-256 verified. The
configuration uses the pinned Bootlin x86-64 glibc toolchain. The
external tree is under `os/`. The image includes project and vendored
license texts. Buildroot's `legal-info` output should also be reviewed
before distributing an image.

## Fuzzing and measurements

`TC_FUZZ_SECONDS=60 ./build fuzz` runs Clang libFuzzer with ASan and
UBSan against ID3, MP3, WAV and FLAC scanning, the library loader,
configuration and protocol parsers. Crashing
inputs are written to `dist/fuzz/`. Increase the duration for longer
campaigns. A clean short run does not establish exhaustive coverage.

`./build measure` measures 30 search refilters on a generated 10,000-track
library in a Release container. It reports median and p95 latency. Results
depend on the host CPU. Device memory, idle CPU and FLAC CPU on Cortex-A35
require measurements on the corresponding hardware.
