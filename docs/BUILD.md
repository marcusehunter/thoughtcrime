<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Building Thoughtcrime

Release and test builds run in **rootless Podman**, all in one image:
Debian 13 with Nix (`packaging/containers/Containerfile`). Native Linux
packages use Debian's own compilers; portable, PortMaster, Windows and Android
builds use the toolchains pinned in `nix/flake.nix`. Dependencies are fetched
first, then compilation runs with `--network none`. `./build raw` compiles on
the host and `./build nix` uses the Nix flake directly. Android also requires
a user-installed and licensed SDK and NDK. QEMU is needed to boot the system
image. No target needs a foreign-architecture container or binfmt.

## Quick start

```sh
./build                  # interactive menu
./build deps             # install host build tools on Debian 13
./build raw              # build executables directly on the host
./build nix              # enter pinned Nix shell and build executables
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
./build all              # tests and the default desktop package targets
```

Release outputs are written to `dist/<target>/<arch>/` along with
`SHA256SUMS` and `build.log`. Rebuilding a release target replaces its output
directory. Test, fuzz and measurement targets have separate output behavior.

Run `./build doctor` first if Podman is new to this machine. It reports
rootless operation, emulation and cached images. A local Podman CLI does not
normally need a socket. If your environment connects to a remote Podman
service, the socket and its permissions must be available to that environment.
Keep the socket private to your user.

Use `./build test` for the sanitizer test suite. To verify release files, run
`sha256sum -c SHA256SUMS` from the output directory. See
[Configuration and usage](CONFIGURATION.md) for running the installed programs.

## Targets

| Target | Output | Available architectures | Last verification (2026-12-29) |
| --- | --- | --- | --- |
| `debian` | Split `.deb` packages | `x86`, `x86_64`, `arm`, `arm64` | `x86_64` built on Debian 13.8 container |
| `ubuntu` | Split `.deb` packages | `x86`, `x86_64`, `arm`, `arm64` | `x86_64` built on Debian 13.8 container (`SHA256SUMS` OK) |
| `fedora` | Split `.rpm` packages | `x86_64`, `arm64` | `x86_64` built & install/verify/run/remove tested in `fedora:41` (`SHA256SUMS` OK) |
| `rhel` | Split `.rpm` packages | `x86_64`, `arm64` | `x86_64` built via `zig-build.sh` (`glibc <= 2.30`) & install/verify/run/remove tested in `almalinux:9` (`SHA256SUMS` OK) |
| `opensuse` | Split `.rpm` packages | `x86`, `x86_64`, `arm`, `arm64` | `x86_64` built & install/verify/run/remove tested in `opensuse/leap:15.6` (`SHA256SUMS` OK) |
| `arch` | `PKGBUILD`, `.SRCINFO`, packages | `x86`, `x86_64`, `arm`, `arm64` | `x86_64`, `arm64`, `arm`, `x86` built on Debian 13.8 container (`SHA256SUMS` OK) |
| `portable` | Raw binaries | `x86`, `x86_64`, `arm`, `arm64` | `x86_64`, `arm64`, `arm`, `x86` built via Nix (`glibc <= 2.30` & `SHA256SUMS` OK) |
| `appimage` | AppImage bundle | `x86_64`, `arm64` | `x86_64` built via Nix `appimagekit` (`glibc <= 2.29` app binaries; note Nix runtime interpreter below) |
| `portmaster` | Port ZIP | `arm`, `arm64` | `arm64` built via Nix (KMSDRM & `glibc <= 2.30` & `SHA256SUMS` OK); no hardware check |
| `windows` | ZIP with executables | `x86`, `x86_64`, `arm64` | x86_64 cross-compiled with MinGW outside Nix; never run |
| `android` | APK (unsigned by default; signed if keystore env vars set) | `x86`, `x86_64`, `arm`, `arm64` | Not rebuilt since the container change |
| `os` | Kernel and root filesystem | `x86_64` | Not rebuilt since the container change |

RPM targets (`fedora`, `rhel`, `opensuse`) are assembled inside the single
Debian 13 + Nix image by `packaging/rpm/build_rpm.py` (deterministic gzipped
`newc` CPIO payload, RPM v4 headers with immutable region tags, SHA-256
digests). `rhel` compiles via `zig-build.sh` (`glibc <= 2.30`) so binaries run
on RHEL/AlmaLinux 9 (`glibc 2.34`). All three RPM targets have been
install/verify/version/remove tested in `fedora:41`, `almalinux:9`, and
`opensuse/leap:15.6` containers (`rpm -ivh --nodeps`, `rpm -V --nodeps`,
`--version`, `rpm -e`).
Note: Nix's `appimagekit` embeds an AppImage runtime linked to the Nix store
dynamic linker (`/nix/store/.../ld-linux-x86-64.so.2`); swap in a static
Type-2 AppImage runtime before distributing to non-Nix hosts.
The optional `cardputer` target (Stage 11) remains unported.

`./build all` runs unit tests and builds Debian x86_64 and arm64, Arch
x86_64, portable x86_64, Windows x86_64 and PortMaster arm64. Build Android,
the system image, fuzzing and measurements separately. Use `--arch all` on
an individual target only when you want every architecture it dispatches.

## Packages

Each Linux package target splits Thoughtcrime into two packages:

- `thoughtcrime`: `mom`, `moth`, `tpd`, desktop entry, icon, systemd user
  unit (`moth.service`), `LICENSE.md`, `NOTICE`, and the texts in `third_party/licenses/` and
  `third_party/licenses-exempt/`.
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

- The image is tagged with a hash of the Containerfile and base image, so it
  is reused until one of them changes.
- `TC_BASE_IMAGE=docker.io/library/debian@sha256:...` pins the base by digest.
  The default, `debian:trixie-slim`, moves as Debian releases updates.
- Nix toolchains live in the Podman volumes `thoughtcrime-nix13` and
  `thoughtcrime-flake-cache`. The nixpkgs revision is pinned in
  `nix/flake.nix`. Older `thoughtcrime-*` images and volumes can be removed.
- `./build` fetches base images and inputs first, then compiles inside
  `podman run --network none`.

## Portable binaries

`portable` and `portmaster` compile with `zig cc` against glibc 2.30
(`packaging/zig-build.sh`), so the build host's newer C library does not
matter. `packaging/check-elf.sh` fails the build if a program needs a newer
glibc, or any library besides the C library. Sound and video libraries are
loaded only when present.

## Debian cross packages

The `x86`, `arm` and `arm64` packages use Debian's cross compilers and the
multiarch `-dev` packages of the target. The build fails if SDL ends up without
ALSA, PulseAudio, X11, Wayland or KMSDRM. Opus intrinsics are off for `armhf`,
which does not assume NEON.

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
PortMaster builds cross-compile with zig; no foreign container is used.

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

Install and license the Android SDK yourself before building. Use the SDK Manager to install the required components and review their licenses. The build
expects platform 35, build-tools 35.0.0 and NDK 27.2.12479018. The SDK is
mounted read-only in the build container. No license is accepted by the build.

```sh
TC_ANDROID_SDK=/path/to/Android/Sdk ./build android --arch arm64
```

You can also sign automatically during the build by passing your own keystore
(kept outside the repository):

```sh
TC_ANDROID_SDK=/path/to/Android/Sdk \
TC_ANDROID_KEYSTORE="$HOME/private/thoughtcrime.jks" \
TC_ANDROID_KEY_ALIAS=thoughtcrime \
TC_ANDROID_KS_PASS='...' \
./build android --arch arm64
```

The output is `thoughtcrime-unsigned.apk` (plus `thoughtcrime-signed.apk` when
signing variables are provided) in `dist/android/<arch>/`. Signing and device
installation remain manual. The app requires Android 13 or newer.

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

### Sign and install an APK

Use your own signing key and keep the keystore outside the repository. If you
already have a key for this app, use the same key for updates. The SDK's
`apksigner` can sign the assembled APK.

```sh
SDK=/path/to/Android/Sdk
"$SDK/build-tools/35.0.0/apksigner" sign \
  --ks "$HOME/private/thoughtcrime.jks" \
  --out "$HOME/thoughtcrime-signed.apk" \
  dist/android/arm64/thoughtcrime-unsigned.apk
"$SDK/build-tools/35.0.0/apksigner" verify "$HOME/thoughtcrime-signed.apk"
```

If you need a new key, create one with `keytool -genkeypair` and store it
securely. Do not commit keys or passwords. With a device connected and
authorized for USB debugging, you can install the signed APK using
`"$SDK/platform-tools/adb" install "$HOME/thoughtcrime-signed.apk"`.
Select the APK architecture that matches the device.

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

## Known working tool versions

The image installs its packages (GCC, CMake, dpkg-dev, Nix, makepkg, clang and
the X11, Wayland and audio development files) from Debian 13 when it is built,
so their versions can advance over time. The Nix flake pins nixpkgs revision
`50ab793786d9`, which provides zig 0.13 and the MinGW toolchains. Android
builds require SDK platform 35, build-tools 35.0.0 and NDK 27.2.12479018. The
Android app minimum is API 33. The OS image uses Buildroot 2025.02.1.

On a Debian 13 host, `./build deps` installs the native build prerequisites
with apt. Review the package list in the script before running it. Then use
`./build raw`; the four executables are copied to `dist/raw/host/bin/`. This
mode does not create a distributable package and links against host libraries.
The Nix mode needs Nix installed with flakes enabled and writes to the same
output directory. Podman remains required for package, test, cross-platform
and system-image targets.
