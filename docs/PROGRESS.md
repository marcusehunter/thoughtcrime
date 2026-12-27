<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 0 (skeleton and build system) — complete
- **Done:**
  - Read `docs/SPEC.md`; drafted and got approval on Stage 0 plan.
  - Layout created: `src/{common,scan,daemon,ui,settings,platform}`, `tests/`, `docs/`, `third_party/licenses/`, `packaging/{common,debian,arch,containers}`, `os/`, `tools/`, `nix/`.
  - Fetched official unchanged PolyForm Noncommercial 1.0.0 text into `LICENSE.md` (4563 bytes); created `NOTICE` and `README.md`.
  - C11 skeleton with `-std=c11 -pedantic -Wall -Wextra -Werror`, platform contract (`tc_platform.h` + `tc_platform_posix.c`), stub `recdep`, `moart`, `tpd`, `thoughtcrime-settings`, and CTest runner with ASan/UBSan.
  - Podman-only reproducible `./build` system (`--list`, `doctor`, `test`, `all`, interactive menu), fetch-then-offline (`--network none`) builds, split `thoughtcrime` and `thoughtcrime-settings` packages, desktop entries, icon, `moart.service`, `PKGBUILD`, `.SRCINFO`, `docs/BUILD.md`, and `nix/flake.nix`.
  - Verified: `./build test` (1/1 passed, ASan/UBSan, `--network none`); `debian/x86_64` and `arch/x86_64` installed and ran `--version` in fresh containers; `debian/arm64` cross-built cleanly (`ELF64`, `AArch64`); `portable/x86_64` max glibc symbol is `GLIBC_2.2.5` (<= 2.30); two builds from different source paths produced identical `SHA256SUMS` for `debian/x86_64` and `portable/x86_64`; second run reused cached images.
- **Next:** Stage 1 (`recdep` and the library). Show short plan and wait for "go".
- **Open problems:**
  - Confirm copyright name in `NOTICE` (`Marcus "Vũ" Edwin Hunter`, taken from `HEAD:LICENSE.md`).
  - `debian/arm64` runtime test was not executed because host `/proc/sys/fs/binfmt_misc/` has no `qemu-aarch64` handler.
  - `nix/flake.lock` not yet generated (Nix cross-build targets start in Stage 8/9/11).
  - `ubuntu`, `fedora`, `rhel`, `opensuse` targets are listed in `--list` and `docs/BUILD.md` as unported.
  - No `AGENTS.md` yet (deferred until after Stage 4).
- **Changes to the spec:**
  - All builds and tests run in rootless Podman so the host system stays untouched.

## Log

- **2026-12-27:** Started Stage 0. Read full `docs/SPEC.md`. Created Stage 0 plan; user approved it. Removed obsolete `.gitmodules` and replaced old prototype skeleton. Fetched official PolyForm Noncommercial 1.0.0 text into `LICENSE.md`. Used `Marcus "Vũ" Edwin Hunter` from `HEAD:LICENSE.md` in `NOTICE` pending confirmation.
- **2026-12-27:** Debian 11 `bullseye-security` returned 404 (EOL in 2026). Updated `packaging/containers/Containerfile.portable` to drop `bullseye-security`/`bullseye-updates` and align `libc6`/`perl-base` to `bullseye` main.
- **2026-12-27:** Completed Stage 0 verification and committed. `./build test` passed (ASan/UBSan). `debian/x86_64` and `arch/x86_64` installed and ran in fresh containers. `debian/arm64` cross-built cleanly (`ELF64`/`AArch64`), not executed (no `qemu-aarch64` binfmt on host). `portable/x86_64` max glibc symbol: `GLIBC_2.2.5`. Reproducibility verified across two different source paths for `debian/x86_64` and `portable/x86_64` (identical `SHA256SUMS`).
