<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime for PortMaster

Place music in `ports/thoughtcrime/music/`. The launcher scans on first
launch. To rescan, run the bundled mom executable with `--scan` and the music
directory while using the same XDG state directory as the launcher.

The launcher starts moth for the session and stops it when the window exits.
For upstream PortMaster submission, capture a real 640x480 `screenshot.jpg`
(under 100 KB) from handheld hardware and reference it in `port.json` and
`gameinfo.xml`. Device validation is still required for audio output,
screen-off behavior, controller mapping, display drivers and performance.
Logs are in `ports/thoughtcrime/launch.log`.
