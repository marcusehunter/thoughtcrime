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
| `windows` | `.zip` with `.exe` | Nix (`llvm-mingw`) | `x86`, `x86_64`, `arm64` | Stage 8 |
| `android` | `.apk` | Nix | `x86`, `x86_64`, `arm`, `arm64` | Stage 9 |
| `cardputer` | Firmware `.bin` | Nix (`nixpkgs-esp-dev`) | `esp32s3` | Stage 11 (optional) |

\* Best effort / optional.

## Packages

Each Linux package target splits Thoughtcrime into two packages:

- `thoughtcrime`: `recdep`, `moart`, `tpd`, desktop entry, icon, systemd user
  unit (`moart.service`), `LICENSE.md`, `NOTICE`, and `third_party/licenses/`.
- `thoughtcrime-settings`: `thoughtcrime-settings`, desktop entry,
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
  and `nix/flake.lock`.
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
