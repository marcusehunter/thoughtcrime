<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Verification

## Automated checks

- Run `./build test` for ASan/UBSan unit tests, including the virtual
  audio device and protocol-to-playback integration.
- Run `TC_FUZZ_SECONDS=60 ./build fuzz` for a short parser smoke test.
  Longer runs are needed for a release decision.
- Run `./build measure` for the 10,000-track search benchmark.
- Build each Android ABI with the installed SDK and NDK. APK assembly
  alone does not verify device playback.
- Boot the QEMU image using `os/run-qemu.sh`. Check the serial log,
  framebuffer display, keyboard and gamepad input, audio output and shutdown.
  The QEMU smoke test verified boot, visible output and Tab navigation.

## Device checks

### Android

- Import supported audio through the document picker and verify originals
  remain unchanged. Reopen the app and check the indexed library.
- Play, pause, seek, skip, queue and repeat tracks. Verify gapless
  transitions, smart shuffle, ratings and temporary block expiry.
- Close the player window and turn off the screen. Verify playback,
  notification controls, lock-screen controls and audio focus changes.
- Disconnect headphones during playback and confirm pause.
- Repeat on each supported ABI and check service shutdown and restart.

### Windows and PortMaster

- Verify Windows Unicode paths, named-pipe clients and focused media keys.
  Global media-key support remains unimplemented.
- On PortMaster hardware, verify the 640×480 display, controller mapping,
  scan progress, screen-off playback and clean exit. Capture a real
  640×480 screenshot for submission.

### Performance

For the specification's 10,000-track workload, measure private memory of
the daemon and UI, daemon CPU during FLAC playback on Cortex-A35, UI CPU
while idle and search latency. The local search benchmark covers the last
measurement. A five-second x86_64 container sample with a synthetic
10,000-track library measured 848 KiB private memory for `moth`, 8,880 KiB
for `tpd`, and 0.0% idle CPU for both. The UI ran under Xvfb. Repeat on
target hardware. Cortex-A35 FLAC CPU remains unmeasured.
