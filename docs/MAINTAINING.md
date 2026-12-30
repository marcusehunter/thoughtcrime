<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Maintaining and Building Thoughtcrime

Operational guide for building, verifying, signing and maintaining Thoughtcrime
across all supported targets. For architecture details see
[ARCHITECTURE.md](ARCHITECTURE.md); for day-to-day player configuration see
[CONFIGURATION.md](CONFIGURATION.md); for target-by-target verification history
see [PROGRESS.md](PROGRESS.md).

## Prerequisites

- **Container builds (recommended):** rootless Podman on the host. Every
  container target runs inside one Debian 13 + Nix image built from
  `packaging/containers/Containerfile`. Inputs are fetched first; compilation
  runs with `--network none`.
- **Host-native builds (`./build raw` / `./build deps`):** Debian 13 with
  CMake, Ninja, GCC and the SDL/X11/Wayland/ALSA/PulseAudio development
  packages.
- **Nix-native build (`./build nix`):** Nix with flakes enabled.
- **Android builds:** user-installed and licensed Android SDK containing
  `platforms/android-35`, `build-tools/35.0.0` and `ndk/27.2.12479018`.
- **Android signing:** your own keystore kept outside the repository.
- **QEMU system image boot test:** `qemu-system-x86_64` on the host.

Run `./build doctor` to confirm Podman, rootless mode, host architecture,
`SOURCE_DATE_EPOCH` and whether the container image is already cached.

## Environment variables

### Host variables passed to `./build`

| Variable | Default | Used by | Purpose |
| --- | --- | --- | --- |
| `SOURCE_DATE_EPOCH` | Latest Git commit timestamp (fallback `1700000000`) | All targets | Deterministic timestamps for archives, packages and builds. Set explicitly to compare two builds for reproducibility. |
| `TC_BASE_IMAGE` | `docker.io/library/debian:trixie-slim` | Container image build | Base image reference. Pin by digest (`docker.io/library/debian@sha256:...`) for fully repeatable image rebuilds. |
| `TC_CLEAN_CONTAINER` | `0` | `./build` | When set to `1`, an `EXIT` trap removes the newly built container image (`localhost/thoughtcrime:13-<hash>`) when `./build` finishes. Every `podman run` already passes `--rm`, so build containers are always ephemeral. |
| `TC_VERBOSE` | `1` | `./build` | When `1` (default), streams container output live via `tee` alongside progress bars while still writing `build.log`. Set to `0` for quiet log-only output (last 30 lines printed on failure). |
| `TC_FUZZ_SECONDS` | `60` | `./build fuzz` | Fuzz duration in seconds (`1`..`99999`). |
| `TC_ANDROID_SDK` | *(required)* | `./build android` | Absolute path to your installed Android SDK directory (mounted read-only at `/sdk`). |
| `TC_ANDROID_KEYSTORE` | *(optional)* | `./build android` | Path to your signing keystore (mounted read-only at `/keystore/release.ks`). When set, `./build android` also produces and verifies `thoughtcrime-signed.apk`. |
| `TC_ANDROID_KEY_ALIAS` | *(optional)* | `./build android` | Key alias passed to `apksigner --ks-key-alias`. |
| `TC_ANDROID_KS_PASS` | *(optional)* | `./build android` | Keystore password passed via `apksigner --ks-pass env:TC_ANDROID_KS_PASS`. |
| `TC_ANDROID_KEY_PASS` | *(optional)* | `./build android` | Key password passed via `apksigner --key-pass env:TC_ANDROID_KEY_PASS` when different from the keystore password. |

### Packaging and script variables (internal / advanced)

| Variable | Default | Used by | Purpose |
| --- | --- | --- | --- |
| `TC_ZIG` | `zig` | `packaging/zig-build.sh` | Path to the `zig` compiler executable when invoking `zig-build.sh` directly. |
| `ZIG_GLOBAL_CACHE_DIR` | Temporary directory | `packaging/zig-build.sh` | Override Zig's compilation cache directory. |
| `XDG_CONFIG_HOME` | `~/.config` | `mom`, `moth`, `tpd`, `prefd` | Base directory for `thoughtcrime/moth.conf`. |
| `XDG_STATE_HOME` | `~/.local/state` | `mom`, `moth`, `tpd` | Base directory for `.tclib` generations, `current` pointer, playback state and logs. |
| `XDG_RUNTIME_DIR` | System default | `moth`, `tpd` | Directory for the local IPC socket. `Thoughtcrime.sh` sets `/tmp/thoughtcrime` on PortMaster because FAT partitions cannot hold sockets. |

Never commit keystores, passwords or generated `dist/` output to Git.

## Building targets

Use `./build --list` as the authoritative table of targets and architectures.
Outputs are written to `dist/<target>/<arch>/` together with `SHA256SUMS` and
`build.log`.

### Desktop and server Linux packages

```sh
./build debian --arch x86_64        # also: x86, arm, arm64, all
./build ubuntu --arch x86_64        # also: x86, arm, arm64, all
./build fedora --arch x86_64        # also: arm64, all
./build rhel --arch x86_64          # also: arm64, all (built via zig-build.sh, glibc <= 2.30)
./build opensuse --arch x86_64      # also: x86, arm, arm64, all
./build arch --arch x86_64          # also: x86, arm, arm64, all
./build portable --arch x86_64      # also: x86, arm, arm64, all (glibc <= 2.30)
./build appimage --arch x86_64      # also: arm64, all
```

### Handheld, desktop cross-builds and system image

```sh
./build portmaster --arch arm64     # ARM only: arm, arm64, all
./build windows --arch x86_64       # also: x86, arm64, all
./build os --arch x86_64            # Buildroot/QEMU development image
```

### Android build and signing

Build an unsigned APK:

```sh
TC_ANDROID_SDK=/path/to/Android/Sdk ./build android --arch arm64
```

Supported Android architectures: `x86`, `x86_64`, `arm`, `arm64` (or `all`).

Build and sign in one step (Android 13+ requires APK Signature Scheme v2/v3;
`jarsigner` alone will be rejected by the OS):

```sh
TC_ANDROID_SDK=/path/to/Android/Sdk \
TC_ANDROID_KEYSTORE="$HOME/private/thoughtcrime.jks" \
TC_ANDROID_KEY_ALIAS=thoughtcrime \
TC_ANDROID_KS_PASS='your-keystore-password' \
./build android --arch arm64
```

To sign an already-built unsigned APK manually:

```sh
SDK=/path/to/Android/Sdk
"$SDK/build-tools/35.0.0/apksigner" sign \
    --ks "$HOME/private/thoughtcrime.jks" \
    --ks-key-alias thoughtcrime \
    --out "$HOME/thoughtcrime-signed.apk" \
    dist/android/arm64/thoughtcrime-unsigned.apk
"$SDK/build-tools/35.0.0/apksigner" verify "$HOME/thoughtcrime-signed.apk"
```

### Default batch, native and Nix builds

```sh
./build all      # tests + debian (x86_64, arm64), arch, portable, windows, portmaster arm64
./build deps     # install native build dependencies on a Debian 13 host
./build raw      # compile directly on host into dist/raw/host/bin/
./build nix      # compile via ./nix#build flake devShell
```

`./build all` intentionally excludes `android`, `os`, `fuzz` and `measure`.

## Verification and testing

### Automated checks

```sh
./build test                         # ASan/UBSan unit tests (CTest -R '^unit_tests$')
TC_FUZZ_SECONDS=60 ./build fuzz      # libFuzzer parser smoke test (crashes saved to dist/fuzz/)
./build measure                      # 10,000-track search latency benchmark
```

### Checksums

```sh
(cd dist/<target>/<arch> && sha256sum -c SHA256SUMS)
```

### RPM container install/verify/uninstall test

RPM packages are built by `packaging/rpm/build_rpm.py` (deterministic RPM v4
with immutable region tags and gzipped `newc` CPIO payload). Test them in their
target distribution containers without slow repo syncs:

```sh
for spec in \
    "fedora|docker.io/library/fedora:41|dist/fedora/x86_64" \
    "rhel|docker.io/library/almalinux:9|dist/rhel/x86_64" \
    "opensuse|registry.opensuse.org/opensuse/leap:15.6|dist/opensuse/x86_64"
do
    IFS='|' read -r name img dir <<<"$spec"
    echo "=== $name ==="
    podman run --rm -v "$PWD/$dir:/rpms:ro" "$img" bash -euxo pipefail -c '
        rpm -K --nosignature /rpms/*.rpm
        rpm -ivh --nodeps /rpms/thoughtcrime-*.rpm /rpms/prefd-*.rpm
        rpm -V --nodeps thoughtcrime prefd
        mom --version && moth --version && tpd --version && prefd --version
        rpm -e thoughtcrime prefd
        ! rpm -q thoughtcrime && ! rpm -q prefd
    '
done
```

For `rhel`, `build` compiles via `packaging/zig-build.sh` (`glibc <= 2.30`)
so that `tpd` and the other binaries run on RHEL/AlmaLinux 9 (`glibc 2.34`).

### Reproducibility check

Build twice from clean trees (or separate directories) with the same
`SOURCE_DATE_EPOCH` and compare `SHA256SUMS`:

```sh
SOURCE_DATE_EPOCH=1700000000 ./build portable --arch x86_64
```

### Hardware checks (manual)

Container builds cannot verify physical hardware. See [TESTING.md](TESTING.md)
for the full checklist:

- **Windows:** Unicode music/config paths, multi-client IPC, focused-window
  media keys, audio playback.
- **Android:** APK signing and `adb install`, screen-off foreground service
  playback, audio focus loss, headphone unplug, SAF file import and reindexing.
- **PortMaster:** KMSDRM display, controller input, scan progress in
  `launch.log`, screen-off audio, clean exit, and capturing a real 640×480
  `screenshot.jpg` for PortMaster submission.

## Maintaining the project

### Cleanup (build directories, containers and caches)

Every `podman run` in `./build` already passes `--rm`, so ephemeral build
containers are destroyed automatically as soon as each step finishes.

To also delete a newly built container image automatically when `./build`
exits (useful on low-disk machines or CI):

```sh
TC_CLEAN_CONTAINER=1 ./build debian --arch x86_64
```

To clean local build outputs and optional Podman caches, run `./clean` (or
`./build clean`, which delegates to it):

```sh
./clean --dry-run      # preview what would be removed
./clean                # remove dist/, build-dir/, _tc_test_tmp/, .tc-cache/, .podman/, __pycache__
./clean --containers   # also remove localhost/thoughtcrime* containers and images
./clean --volumes      # also remove Nix and Buildroot Podman cache volumes
./clean --all          # remove build directories, containers/images and cache volumes
```

Local build and cache paths (`dist/`, `build-dir/`, `_tc_test_tmp/`,
`.tc-cache/`, `.podman/`, `__pycache__/`) are excluded in `.gitignore`.

### Container image and caches

- The container image tag is derived from `TC_BASE_IMAGE` and the SHA-256 hash
  of `packaging/containers/Containerfile`. Editing the Containerfile
  automatically builds a new tagged image on the next run.
- Persistent Podman volumes used by `./build`:
  - `thoughtcrime-nix13` — Nix store.
  - `thoughtcrime-flake-cache` — locked flake copy for offline `nix develop`.
  - `thoughtcrime-buildroot-dl` / `thoughtcrime-buildroot-bootlin-out` —
    Buildroot source archives and build output.
- Keep everything in the single Debian 13 + Nix image; add new pinned
  toolchains to `nix/flake.nix` rather than creating extra Containerfiles.

### Updating pinned dependencies and versions

- Project version lives in `TC_VERSION` inside `./build` and
  `src/common/tc_version.h` (plus package metadata such as
  `packaging/arch/PKGBUILD` and `.SRCINFO`). Keep them in sync when cutting a
  release.
- Vendored libraries live under `third_party/` and are inventoried in
  `third_party/PINS.md`. Preserve third-party license notices and keep
  project-wide licenses in `LICENSE.md` and `NOTICE`.
- When updating `nix/flake.nix`, run the relevant target once with network
  access so `nix_fetch` refreshes the lock and store in
  `thoughtcrime-flake-cache`.

### Code and build-system conventions

- First-party C code is strict ISO C11 (`-std=c11 -pedantic -Wall -Wextra
  -Werror`). Do not introduce C++.
- Keep OS/platform APIs in `src/platform/` and avoid allocation or locks in
  the real-time audio render callback.
- Do not set `CMAKE_C_EXTENSIONS OFF` globally before adding vendored
  dependencies (`libvorbis` needs `alloca`). Keep `_GNU_SOURCE` scoped to
  `tc_ebur128`, and define `OV_EXCLUDE_STATIC_CALLBACKS` before including
  `vorbis/vorbisfile.h`.
- Run CTest with `-R '^unit_tests$'` so vendored `EXCLUDE_FROM_ALL` targets do
  not inject unrelated tests.
- Add the SPDX header (`SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0`)
  to every new first-party source, script and documentation file.
- Update [PROGRESS.md](PROGRESS.md) and [BUILD.md](BUILD.md) after meaningful
  verification or build-target changes. Record only results that were actually
  run.
- Check `git status` and `git diff --check` before finishing; do not leave
  generated `dist/` output or Python `__pycache__` changes tracked.
