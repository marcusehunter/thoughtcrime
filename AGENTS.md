<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# AGENTS.md — Thoughtcrime

Instructions for every coding agent working in this repository. The checked-in
source and build scripts describe what exists; do not treat an old roadmap or
an unverified target as implemented behavior.

## Commit authorship and co-authorship — mandatory

Every commit an agent creates or materially contributes to **must identify
that agent with a Git `Co-authored-by` trailer**. Attribution is per commit,
not per branch or conversation.

Use this exact trailer for Codex:

```text
Co-authored-by: Codex <codex@openai.com>
```

Other agents must use their own stable, provider-recognised `Name <email>`
identity. Do not guess an identity or invent an email address; ask the user
when the agent's canonical identity is unavailable. A human contributor's
identity may remain the primary author/committer, and existing human or agent
co-author trailers must be preserved.

When more than one agent materially contributed to the same commit, include a
separate `Co-authored-by:` trailer for **each** of them. Keep every existing
co-author and add the missing contributors; never replace one agent's trailer
with another's, collapse multiple contributors into a single generic
"AI" entry, or add an agent that did not contribute to that particular commit.
Put trailers after the commit message body, separated by a blank line. Before
finishing a commit, inspect it with:

```sh
git show -s --format=%B HEAD
git interpret-trailers --parse <(git show -s --format=%B HEAD)
```

If the user asks for a patch rather than a commit, put the same trailer in the
patch's commit-message metadata so it survives `git am`. Do not change the
configured human author or committer merely to add an agent credit. This is a
repository instruction; Git does not enforce it automatically.

Do not create, amend, rebase or push commits unless the user explicitly asks.
When commits are authorised, follow the attribution rules above for each one.

## Source of truth

- The code, `CMakeLists.txt`, `build`, `packaging/`, `nix/` and platform
  manifests define the current implementation and supported build paths.
- [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md) documents current architecture
  and known limitations.
- `docs/API.md`, `docs/LIBRARY_FORMAT.md`, `docs/BUILD.md`,
  `docs/CONFIGURATION.md` and `docs/TESTING.md` are the maintained technical
  references for their respective interfaces.
- `docs/SPEC.md` is an archived initial design plan, not the current source of
  truth. Do not implement features merely because they appear in that plan.
- Update `docs/PROGRESS.md` after meaningful implementation or verification
  work. Record what changed, what was actually run, and what remains unknown.
  Never invent test results or claim hardware support from a cross-build.

## Build and test commands

The release/test orchestrator is `./build`. Container targets require rootless
Podman. Inputs are fetched before compilation; container compilation runs with
networking disabled.

```sh
./build --list                         # authoritative target/architecture list
./build doctor                         # Podman, rootless mode and cache checks
./build test                           # ASan/UBSan unit tests
./build debian --arch x86_64           # split Debian packages
./build debian --arch arm64
./build arch --arch x86_64             # PKGBUILD, .SRCINFO and package
./build portable --arch x86_64         # zig-built binaries, glibc <= 2.30
./build portmaster --arch arm64        # also supports arm and x86_64
./build windows --arch x86_64          # also lists x86 and arm64
TC_ANDROID_SDK=/path/to/sdk ./build android --arch arm64
./build os --arch x86_64               # Buildroot/QEMU image
TC_FUZZ_SECONDS=60 ./build fuzz       # parser fuzz smoke test
./build measure                        # 10,000-track search benchmark
./build all                            # tests + default desktop package targets
```

`./build all` does not include Android, the OS image, fuzzing or measurements.
`./build --list` is authoritative: some menu entries are intentionally marked
unported. `./build raw` builds against host libraries; `./build nix` uses the
pinned development shell; `./build deps` installs native prerequisites on a
Debian 13 host. Do not claim a target works merely because its compiler ran.
Release artifacts go under `dist/`; do not commit generated `dist/` output.

## Repository layout

- `src/common/` — portable C11 library, text, configuration, version and
  smart-shuffle logic.
- `src/scan/` — `mom`: format/tag readers, loudness and mood estimation,
  incremental scanner and `.tclib` writer.
- `src/daemon/` — `moth`: decoders, ring buffer, audio engine, playback state,
  persistence and protocol dispatcher.
- `src/ui/` — `tpd`: LVGL views, theme, UI-independent app model/client and SDL2
  window/input loop.
- `src/settings/` — `prefd` INI editing library and CLI.
- `src/platform/` — operating-system abstractions and platform-specific
  implementations. Keep POSIX/Win32 APIs out of portable core modules.
- `android/` — thin Java activity/service layer and manifest; native code is
  built through the Android CMake path.
- `tests/` — C11 unit-test runner and test modules; `tools/` — simulator and
  benchmark programs.
- `third_party/` — pinned vendored dependencies. `third_party/PINS.md` is the
  version/license inventory.
- `packaging/`, `nix/`, `os/` — container/toolchain setup, package scripts,
  Buildroot external tree and QEMU runner.
- `docs/` — maintained reference docs plus the archived original plan.

## Engineering rules

- Project C code is ISO C11: `-std=c11 -pedantic -Wall -Wextra -Werror`.
  Do not introduce C++; the Java code is limited to Android integration.
- Keep OS APIs in `src/platform/` (with the Android Java service/activity as
  the platform integration layer). Keep common/library/shuffle/protocol logic
  independent of SDL, LVGL, sockets and platform headers.
- Preserve the real-time audio contract: **no allocation and no locks in the
  audio render callback**. No busy polling loops. Decode/scan work belongs
  outside that callback.
- `moth` and `tpd` must not parse tags or perform library-wide audio analysis;
  `mom` does that work before playback. Do not create one LVGL object per
  track; lists must remain virtualised.
- Never modify source music. Treat media tags, INI files, library files and IPC
  input as untrusted. Bound buffers, validate offsets/counts and check all
  operations that can fail.
- Write mutable state and published library pointers atomically. Never rewrite
  a library generation that a reader may have open.
- Keep core algorithms usable without assuming `mmap`, multiple processes or
  a large heap. Cardputer is not currently implemented; this constraint is a
  portability discipline, not permission to claim a Cardputer port exists.
- Keep builds reproducible: honour `SOURCE_DATE_EPOCH`, remap source/build
  paths where supported and sort generated file lists.
- Add tests for changed behavior. Update the API/library/configuration docs in
  the same change when changing an externally visible format or behavior.
- Add the repository SPDX header to every new first-party source, script and
  documentation file. Do not overwrite third-party license notices.

## Known build-system traps

- Do **not** set `CMAKE_C_EXTENSIONS OFF` globally before adding vendored
  dependencies: the pinned libvorbis build needs `alloca`. Keep strict C11
  flags on the project's `tc_options` target instead.
- Define `_GNU_SOURCE` only for `tc_ebur128` (needed by that vendored source).
- Define `OV_EXCLUDE_STATIC_CALLBACKS` before including
  `vorbis/vorbisfile.h`, or strict warnings can fail the build.
- Run CTest with `-R '^unit_tests$'`; vendored `EXCLUDE_FROM_ALL` projects may
  expose unrelated test definitions.
- Keep one Debian 13 + Nix container image. Add pinned toolchains to
  `nix/flake.nix`, not a second Containerfile.
- Zig cross-builds can accidentally pick up host `/usr/include` headers.
  Preserve the sysroot/header isolation in `packaging/zig-build.sh` and keep
  the glibc symbol-version check in `packaging/check-elf.sh`.
- With LVGL 9.6.1, use `LV_COLOR_FORMAT_DEFAULT LV_COLOR_FORMAT_XRGB8888`, not
  the old `LV_COLOR_DEPTH` setting. Keep the known `LV_USE_SCALE`/`LV_USE_LINE`
  configuration relationship and use `lv_obj_set_scrollable(obj, false)` for
  scrollability.
- Check `git status` before and after work so generated output, local config,
  SDK files and user data are not added accidentally.
