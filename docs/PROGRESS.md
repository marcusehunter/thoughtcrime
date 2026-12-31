<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Progress

- **Stage:** 10, plus a review pass (2026-12-29): rename, background daemon,
  usable player window, one build image. Stage 11 (Cardputer) not started.
- **Done this pass:**
  - Ministry of Music renamed to Ministry of Metadata.
  - `tpd` starts `moth` detached; `moth` has a tray icon, `--detach`,
    `--stop` and clean signal handling; the player or the user can stop it.
  - `tpd` could only draw the library before; it is now a usable player.
  - Fixed: NEXT ignored shuffle, TOP and WHY were stubs, album shuffle ran in
    file order, seeking reported position 0.
  - All container targets use one Debian 13 + Nix image. Fixed: portable and
    PortMaster builds did not target an old glibc; PortMaster lacked headers
    for its only video driver; ARM and 32-bit x86 Debian packages had no ALSA
    or X11.
- **Verification (2026-12-29):** Debian 13 and the Nix cache were unreachable,
  so the Containerfile was built on an Ubuntu 24.04 stand-in.
  - In it: ASan/UBSan tests, all four Debian packages, the Arch packages, a
    61-second fuzz run (24,499 inputs) and the search benchmark (0.33 ms
    median, 10,000 tracks) succeeded.
  - Portable and PortMaster compile steps ran in it with zig 0.13 from PyPI;
    highest glibc symbol 2.29. Tests passed on x86_64, and under QEMU on arm64
    and arm. The portable player started its daemon under Xvfb.
  - The tray was tested over a private D-Bus with a test watcher, not on a
    real desktop.
  - Windows x86_64 cross-compiled with Ubuntu's MinGW; nothing was run.
- **Open problems:**
  - Not run since the container change: `./build portable`, `portmaster`,
    `windows` and `android` through their Nix shells, and `os`.
  - No check on Windows, Android or handheld hardware, or a real Debian 13.
  - No CJK glyphs in the player font.
  - Per-item mood override and mood journeys are not implemented. TOP gives
    one item per category per time block.
  - Android still uses the in-process JNI bridge, not the specified socket.
  - Unported build targets in `./build`: only optional `cardputer` (Stage 11).
  - Newly added targets built on `x86_64` (or `arm64` for PortMaster) but not
    yet tested on their target distros/hardware: `rhel`, `opensuse`, `fedora`
    RPM installs, `appimage` (Nix runtime linker caveat — see `docs/BUILD.md`),
    cross-arch `arch`/`portable`.
  - FLAC CPU on Cortex-A35 is unmeasured.
- **Next:** run every `./build` target on a real host, then the hardware
  checklist in [Testing](TESTING.md). Choose quality-of-life items. Stage 11
  is optional; ask first.
- **Changes to the spec:** `mom` (Ministry of Metadata), `moth` (Ministry of
  Truth, Heightened) and `prefd`; `moart.conf` is read if `moth.conf` is
  absent. One Debian 13 + Nix image instead of per-distribution containers.
  zig cc with glibc 2.30 instead of a Debian 11 snapshot. A DejaVu fallback
  font covers Greek and Cyrillic. The licences of the embedded fonts are in
  `third_party/licenses-exempt/`, exempt from PolyForm. Android needs a
  user-installed SDK and NDK. Licenses, signing and publishing stay manual.

## Log

- **2026-12-27:** Completed Stages 0–6 (`b429dd8`, `1678579`, `9055e43`, `2725174`, `0e68c70`, `bc7c5fe`, `6013447`).
- **2026-12-27:** Completed Stage 7. Added `src/settings/tc_ini_edit.{h,c}`, updated `src/settings/main.c`, and added `tests/test_settings.c`. Verified `./build test` (3.14s, ASan/UBSan, `--network none`).

- **2026-12-28:** Began Stage 8 and prepared the cumulative patch. Rootless
  Podman failed at namespace setup before the test build. Review found that
  the earlier daemon does not connect playback state to the audio engine.
  No platform build or hardware result is claimed.

- **2026-12-28:** Continued directly in the working tree at the user's request.
  Removed the previously generated patch. Began Stage 9 and added Android
  service, JNI and build sources. Podman still fails at namespace setup.
  No platform build or device result is claimed.

- **2026-12-28:** Restored Podman access and verified the x86_64 Arch,
  Windows and PortMaster builds and the arm64 Android APK. Connected
  playback to the desktop daemon, added persistent ratings and expiring
  blocks, and completed the Stage 10 QEMU framebuffer smoke test. Device
  playback and the remaining performance targets still need testing.

- **2026-12-28:** Paused feature work and documented build, installation,
  configuration and everyday use. Updated the API transport description to
  reflect the Android JNI implementation. No new platform verification was run.

## Documentation handoff

- Reworked `README.md` with the program names, Linux quick start and links to
  the build, configuration, testing, API and design documents.
- Updated `docs/BUILD.md` with available targets, verified architectures,
  limitations, Podman prerequisites, output locations and Android signing
  instructions. `./build all` covers the default desktop targets and tests.
  Android, OS, fuzzing and measurements run separately.
- Added `docs/CONFIGURATION.md` with scan and playback instructions, controls,
  platform paths, configuration defaults and ranges, `prefd` examples and a
  Linux reload example. Named mood points are parsed, while per-track overrides
  and a named-point editor remain unimplemented.
- Corrected `docs/API.md` to describe Android's in-process JNI bridge and the
  absence of a Cardputer transport.
- Checked local Markdown links and ran `git diff --check` successfully. This
  documentation pass did not run builds or device tests. Previous verification
  results and outstanding hardware checks above still apply.
- Feature development is paused at the user's request. Future agents should
  consult `docs/SPEC.md`, this log and `docs/TESTING.md` before continuing.
  Keep changes in the local working tree, update this log after meaningful
  changes, and leave commits and pushes to the user.

- **2026-12-29 (final cleanup pass):**
  - Implemented single-entry queue removal (`QUEUE\tremove\t<pos>`) in
    `src/daemon/tc_protocol.c`, `TC_ACT_QUEUE_REMOVE` and the **Remove**
    button in `tpd` (`src/ui/tc_app.{h,c}`, `src/ui/tc_ui.c`).
  - Added `queue` and current `mood` (with 2-hour expiry via
    `tc_state_prune_blocks`) persistence to `src/daemon/tc_state.c`,
    aligning the implementation with `docs/ARCHITECTURE.md`.
  - Added unit tests for `QUEUE\tremove\t<pos>`, `queue`/`mood` state
    round-trip, and mood expiry in `tests/test_protocol.c`.
  - Updated `docs/API.md` and `docs/ARCHITECTURE.md`.
  - Verified with the cached container image
    `localhost/thoughtcrime:13-7257ad16e5ef` (rootless Podman 6.2.1,
    `--network none`):
    - `./build test` (ASan/UBSan): passed (3.61 s).
    - `TC_FUZZ_SECONDS=15 ./build fuzz`: passed (3,156 runs, 16 s, 0 crashes).
    - `./build measure`: 10,000-track search median 0.46 ms, p95 1.12 ms.
    - `./build debian --arch x86_64`: built to `dist/debian/x86_64`.
    - `./build arch --arch x86_64`: built to `dist/arch/x86_64`.
  - Remaining unported build targets recorded: `ubuntu`, `fedora`, `rhel`,
    `opensuse`, non-`x86_64` `arch`/`portable`, AppImage, and optional
    `cardputer`. Remaining unimplemented features: per-item mood overrides,
    named mood-point editor, ranked `TOP`, global media keys, Android socket
    IPC, CJK glyphs, and optional mood journeys.

- **2026-12-29 (build targets & PortMaster audit):**
  - Implemented all remaining non-optional build targets inside the single
    Debian 13 + Nix image:
    - `ubuntu` (split `.deb` packages, `x86`, `x86_64`, `arm`, `arm64`).
    - `fedora`, `rhel`, `opensuse` (split `.rpm` packages via new deterministic
      `packaging/rpm/build_rpm.py`).
    - `arch` cross-arch support (`x86`, `x86_64`, `arm`, `arm64`) in
      `packaging/arch/PKGBUILD` and `./build`.
    - `portable` `x86` support in `packaging/zig-build.sh` and `./build`.
    - `appimage` (`x86_64`, `arm64`) via new `appimage` devShell in
      `nix/flake.nix`.
  - Audited `packaging/portmaster/` against official PortMaster packaging docs:
    added `<publisher>` to `gameinfo.xml`, added graceful `moth.$arch --stop`
    in `Thoughtcrime.sh` cleanup, refined `port.json` descriptions, and
    documented the 640×480 `screenshot.jpg` requirement in `README.md`.
  - Verified syntax (`bash -n`, `py_compile`) and built offline on real
    Debian 13.8 container (`localhost/thoughtcrime:13-7257ad16e5ef`) and Nix:
    - `./build ubuntu --arch x86_64`: passed (`SHA256SUMS` OK).
    - `./build fedora --arch x86_64`: passed (`file` reports RPM v3.0 bin
      i386/x86_64; lead/header/CPIO payload integrity checked in Python).
    - `./build rhel --arch x86_64`: passed (`SHA256SUMS` OK).
    - `./build opensuse --arch x86_64`: passed (`SHA256SUMS` OK).
    - `./build portable --arch x86_64`: passed via Nix (`glibc <= 2.30`,
      `SHA256SUMS` OK).
    - `./build portmaster --arch arm64`: passed via Nix (KMSDRM & `glibc <= 2.30`,
      `SHA256SUMS` OK).
    - `./build appimage --arch x86_64`: fixed `appimagekit` attribute in
      `nix/flake.nix` and `TC_VERSION` forwarding in `./build`; built binaries
      (`glibc <= 2.29`) and packed `Thoughtcrime-0.1.0-x86_64.AppImage` (2.1 MB).
      Caveat: Nix's `appimagekit` embeds a Nix-store dynamic linker runtime.
  - Remaining: install-test RPMs on Fedora/RHEL/openSUSE, swap in a static
    Type-2 AppImage runtime for non-Nix hosts, and verify cross-arch
    `arch`/`portable`, Windows, Android, and handheld hardware. Optional
    `cardputer` (Stage 11) remains unported.

- **2026-12-29 (RPM tests, cross-arch builds, arch pruning, signing & cleanup):**
  - Fixed `packaging/rpm/build_rpm.py` to emit RPM v4 immutable region tags
    (`RPMTAG_HEADERIMMUTABLE` / `RPMTAG_HEADERSIGNATURES`), eliminating the
    `RPM v3 packages are deprecated` warning and rpmdb header digest failures.
  - Switched `rhel` in `./build` to compile via `packaging/zig-build.sh`
    (`glibc <= 2.30`) after `almalinux:9` (`glibc 2.34`) rejected the Debian 13
    `tpd` binary (`GLIBC_2.38 not found`).
  - Verified full container RPM lifecycle (`rpm -K --nosignature`,
    `rpm -ivh --nodeps`, `rpm -V --nodeps`, `mom/moth/tpd/prefd --version`,
    `rpm -e`) on `docker.io/library/fedora:41`, `docker.io/library/almalinux:9`,
    and `registry.opensuse.org/opensuse/leap:15.6` — all passed.
  - Pruned `portmaster` to ARM-only (`arm`, `arm64`) in `./build`,
    `packaging/portmaster/Thoughtcrime.sh`, and `docs/BUILD.md`; removed stale
    `dist/portmaster/x86_64/`. `android` retains `x86`, `x86_64`, `arm`, `arm64`.
  - Fixed `packaging/zig-build.sh` to use the target's multiarch directory
    (`aarch64-linux-gnu`, `arm-linux-gnueabihf`, `i386-linux-gnu`,
    `x86_64-linux-gnu`) instead of hardcoding `x86_64-linux-gnu`, fixing the
    SDL2 `XGenericEventCookie` cross-compile failure.
  - Built and verified `SHA256SUMS` for `portable` (`arm64`, `arm`, `x86`; all
    `glibc <= 2.30`) and `arch` (`arm64`, `arm`, `x86`).
  - Added optional Android APK signing via `TC_ANDROID_KEYSTORE`,
    `TC_ANDROID_KEY_ALIAS`, `TC_ANDROID_KS_PASS`, `TC_ANDROID_KEY_PASS` in
    `./build` and `packaging/android/build-apk.sh` (using SDK `apksigner`).
    No Android SDK or keystore is installed on this host, so the existing
    `dist/android/arm64/thoughtcrime-unsigned.apk` remains unsigned.
  - Strictness cleanups in `src/daemon/tc_state.c` (`parse_float_strict` for
    `focus` and `mood`, `%lld` for `expires_at`), `src/daemon/tc_protocol.c`
    (prune expired blocks on `never` block too, accurate `TOP` comment), and
    `src/ui/tc_app.c` (validated `volume`, `focus`, `private_mode` IPC reply
    parsing). Verified `./build test` (ASan/UBSan): 100% passed (6.38 s).
  - Remaining: real-hardware runtime checks on Windows, Android (plus APK
    signing with user keystore), and PortMaster handheld hardware (plus
    capturing a real 640×480 `screenshot.jpg`). Static Type-2 AppImage runtime
    and optional `cardputer` (Stage 11) remain open.

- **2026-12-30 (PortMaster KMSDRM/launcher fixes & QEMU arm64 verification):**
  - Fixed `src/ui/tc_ui.c` so `run_window()` does not force
    `SDL_HINT_FRAMEBUFFER_ACCELERATION="0"` or `SDL_RENDERER_SOFTWARE` when
    the active SDL video driver is `kmsdrm` (SDL2's KMSDRM backend has no
    window framebuffer implementation, causing an immediate exit with
    `Window framebuffer support not available`). Now prefers
    `SDL_RENDERER_ACCELERATED` on `kmsdrm` with fallback to
    `SDL_RENDERER_SOFTWARE`, keeping software-first with accelerated fallback
    on other drivers.
  - Updated `packaging/portmaster/Thoughtcrime.sh`: removed `set -u` so CFW
    `control.txt`/`mod_*.txt` scripts with unset variables do not abort
    before launch; opened `launch.log` immediately after `mkdir -p`; waited
    up to 5 s for `$XDG_RUNTIME_DIR/thoughtcrime/moth.sock` before launching
    `tpd.$arch` to avoid `tpd` trying to spawn `moth` without the `.$arch`
    suffix.
  - Ran `bash -n packaging/portmaster/Thoughtcrime.sh` (OK), `./build test`
    (ASan/UBSan: 1/1 passed, 3.59 s), and `./build portmaster --arch arm64`
    (`SHA256SUMS` OK; `mom`/`moth`/`tpd` glibc 2.29, `prefd` glibc 2.28).
  - Verified the rebuilt `dist/portmaster/arm64/thoughtcrime.zip` under
    `qemu-aarch64` with the build container's `aarch64-linux-gnu` sysroot:
    `mom/moth/tpd --version`, `mom --scan` on an empty directory, `tpd --size
    640x480 --screenshot` (921,654-byte BMP), and `moth --headless --no-tray`
    + `tpd` (`SDL_VIDEODRIVER=dummy`) + `moth --stop` (socket ready in ~100 ms,
    clean stop exit 0).
  - Checked QEMU 11.2.0 and CFW docs: no Allwinner H700 machine model or
    official muOS/KNULLI/PaperPlane desktop VM/simulator exists.
  - Real RG35XX H test feedback: PaperPlane displays and runs Thoughtcrime;
    KNULLI launched cleanly (`launch.log.knulli` showed only `mom`'s scan
    output with no `tpd`/`moth` errors) but displayed a black screen;
    Function + Start did not exit.
  - Inspected KNULLI SD card `gamecontrollerdb.txt` (`guide:b10`, `start:b9`,
    `back:b8`), `mod_knulli.txt`, `libgl_knulli.txt`, and
    `libgl_PaperPlane.txt`. Updated `src/ui/tc_ui.c` to:
    - quit on `GUIDE + START` or `BACK + START` (either press order);
    - use `SDL_WINDOW_FULLSCREEN_DESKTOP` on `kmsdrm`;
    - set `SDL_SetTextureBlendMode(texture, SDL_BLENDMODE_NONE)`, call
      `SDL_RenderClear`, and present twice on the initial `kmsdrm` frame;
    - log chosen SDL video driver, renderer name/flags, size, and texture or
      render-copy errors to `stderr`.
  - Re-ran `./build test` (ASan/UBSan: 1/1 passed, 3.24 s), `./build
    portmaster --arch arm64` (`SHA256SUMS` OK; glibc <= 2.29), and
    `qemu-aarch64` smoke check (`tpd: video=dummy renderer=software
    flags=0xd size=640x480`).
  - Remaining: re-test on RG35XX H (KNULLI black screen check, Function +
    Start exit, audio output, and capturing a 640×480 `screenshot.jpg`).
  - Second RG35XX H KNULLI diagnostic log identified the root cause:
    KNULLI on H700 exposes no `/dev/dri` directory (`ls: cannot access
    '/dev/dri': No such file or directory`), so statically linked SDL2 fell
    back to `video=offscreen` (black screen) or exited with `kmsdrm not
    available` when forced. Function + Start exited `tpd.aarch64` cleanly
    (`exited with 0`).
  - Added `/dev/fb0` fallback binary `tpd-fb.<arch>` (`-DTC_FRAMEBUFFER_OUTPUT=ON`)
    to `build_portmaster()` in `./build`; updated
    `packaging/portmaster/Thoughtcrime.sh` to select `tpd.$arch` when
    `/dev/dri/card*` exists and `tpd-fb.$arch` otherwise; added
    `BTN_MODE`+`BTN_START` / `BTN_SELECT`+`BTN_START` exit handling and a
    500 ms `poll()` timeout to `src/platform/tc_framebuffer.c`; avoided
    redundant redraws in `src/ui/tc_ui.c`'s fbdev loop.
  - Verified `bash -n packaging/portmaster/Thoughtcrime.sh`, `bash -n build`,
    `./build test` (ASan/UBSan: 1/1 passed, 3.32 s), `./build portmaster
    --arch arm64` (`SHA256SUMS` OK; `tpd-fb.aarch64` glibc 2.29, needs only
    `libm.so.6 libpthread.so.0 libc.so.6`), and `qemu-aarch64` checks on
    `tpd-fb.aarch64` (`--version`, `--size 640x480 --screenshot` -> 901 KB BMP).
  - Researched PortMaster & CFW SDL2 conventions: official PortMaster guidance
    prefers dynamically linking host `libSDL2-2.0.so.0` (so KNULLI's custom
    `mali` fbdev SDL2 driver works directly alongside KMSDRM/Wayland CFWs).
    Kept static SDL2 + `tpd-fb` fallback for now to preserve zero-dep
    packaging (`packaging/check-elf.sh`).
  - Remaining: re-test rebuilt zip on KNULLI (`tpd-fb.aarch64`) and PaperPlane
    (`tpd.aarch64`), verify audio output, and capture a 640×480
    `screenshot.jpg`.
