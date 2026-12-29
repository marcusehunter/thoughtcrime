<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Configuration and usage

## Scan and play

On desktop, point `mom` at a music directory. It writes a library index in the
state directory and leaves the music untouched.

```sh
mom --scan "$HOME/Music"
```

Start `moth` and then `tpd`. Installed Linux packages also provide the
`moth.service` systemd user service.

```sh
systemctl --user start moth.service
tpd
```

Use `systemctl --user stop moth.service` to stop the service. For a manual
session, run `moth` in a terminal and use the daemon's `QUIT` command for a
clean shutdown. See [Daemon API](API.md) for the protocol. Closing the desktop
window leaves the daemon running.

Rescan after adding or removing music. Restart the daemon and reopen the
player to pick up the new index, or use the daemon's `RELOAD` command and
reopen the player if needed. Keep only one daemon running per socket.

To use a separate state directory, pass it to both the scanner and daemon and
give the UI the matching library file. The UI loads the index named by
`current` in the default state directory unless `--library` is supplied.

```sh
mom --scan "$HOME/Music" --out "$HOME/my-tc-state"
moth --state "$HOME/my-tc-state"
```

In another terminal, point the player at the current index.

```sh
state_dir="$HOME/my-tc-state"
tpd --library "$state_dir/$(cat "$state_dir/current")"
```

For a separate socket, pass the same `--socket <path>` to `moth` and `tpd`.
Use `moth --help`, `tpd --help` and `mom --help` for the available options.
`--headless` is intended for non-interactive testing. The daemon's headless
mode uses a null audio output.

## Running the player and daemon

Start `tpd`. If no daemon is running it starts `moth` from the same directory
(or from `PATH`), detached, so closing the window leaves the music playing.
Stop the daemon with the player's "Quit daemon" button or Ctrl+Q, with the
tray icon's "Quit daemon", or with `moth --stop`. To have the daemon exit
when the last player window closes, set `stop_with_player = 1` under
`[daemon]` in `moth.conf`. `tray = 0` hides the tray icon. The other daemon
options are listed in [API.md](API.md).

## Player controls

| Action | Keyboard | Controller |
| --- | --- | --- |
| Move | Arrow keys, Page Up, Page Down | D-pad |
| Play or choose | Enter | A |
| Back or close menu | Escape, Backspace | B |
| Change tab | Tab, Shift+Tab | Shoulder buttons |
| Open the Mood tab | | Back / Select |
| Play or pause | Space, media play | Start |
| Next, previous | N, P, media keys | |
| Seek back, forward | [ and ] | |
| Volume | - and = | |
| Search | / or Ctrl+F | |
| Add to queue | Q | X |
| Rate | R | Y |
| Track menu | M, menu key | |
| Why this track | W | |
| Shuffle, repeat mode | S, E | Left, right stick click |
| Lift | L | |
| Stop the daemon and close | Ctrl+Q | |

With a mouse, double-click a track to play it, right-click it for its menu,
click or drag the seek and volume bars, and click the Mood pad to set a mood.
Media keys work while the player window has focus; the Linux tray menu works
from anywhere. Controller mappings depend on the device and SDL configuration.

## File locations

| Platform | Config directory | State directory |
| --- | --- | --- |
| Linux | `$XDG_CONFIG_HOME/thoughtcrime` or `~/.config/thoughtcrime` | `$XDG_STATE_HOME/thoughtcrime` or `~/.local/state/thoughtcrime` |
| Windows | `%LOCALAPPDATA%/thoughtcrime` | Same directory |
| PortMaster | `ports/thoughtcrime/config/thoughtcrime` | `ports/thoughtcrime/state/thoughtcrime` |
| Android | App-private files directory, under `config` | App-private storage |

On Linux, XDG variables must contain absolute paths. The default local socket
is `$XDG_RUNTIME_DIR/thoughtcrime/moth.sock` when that variable is set to an
absolute path. Otherwise it is in the state directory. Windows uses a named
pipe derived from the socket path. Android communicates through JNI.

The state directory contains the index and playback state. Keep it writable
and private to your user. Use `moth --config <dir>` to select another config
directory. The scanner and UI use the default paths unless explicitly
overridden with their own options.

## Audio and shuffle settings

Create `moth.conf` in the config directory. All settings are optional and the
following values are the defaults.

```ini
[audio]
output_rate = 48000
ring_ms = 1000
replaygain = track
preamp_db = 0.0
clip_prevent = 1

[shuffle]
default_mode = smart
focus = 2.0
```

| Setting | Accepted values | Meaning |
| --- | --- | --- |
| `output_rate` | 8000–384000 | Requested output sample rate in Hz |
| `ring_ms` | 50–10000 | Audio ring buffer duration in milliseconds |
| `replaygain` | `track`, `album`, `off` | ReplayGain mode |
| `preamp_db` | -24 to 24 | Preamp gain in dB |
| `clip_prevent` | `0` or `1` | Enable clipping prevention |
| `default_mode` | `off`, `album`, `plain`, `smart` | Initial shuffle mode |
| `focus` | 0.5–5.0 | Smart shuffle focus |

Values are case sensitive. Lines may include `#` or `;` comments. Invalid
recognized values are skipped and reported as warnings. Unknown keys are
ignored. The desktop daemon can read the older `moart.conf` when
`moth.conf` is absent.

The daemon reads configuration on startup and on `RELOAD`. Restart it after
changing the output rate or ring size so the audio engine is recreated.
Saved playback preferences can take precedence over initial shuffle defaults.

## Mood points

The optional `moods.conf` file accepts up to 32 named points. Each point is
an energy and brightness pair, with both values between -1 and 1.

```ini
[points]
Jolly = 0.6, 0.7
Calm = -0.6, 0.4
```

These points are parsed into configuration. A per-track override section is
not currently supported, and the desktop UI does not expose a named-point
editor. The daemon protocol accepts numeric mood coordinates.

## Edit settings with prefd

`prefd` edits a specified INI file and writes changes atomically. It retains
unmodified lines, including comments. The parent directory must exist.

```sh
config_dir="${XDG_CONFIG_HOME:-$HOME/.config}/thoughtcrime"
mkdir -p "$config_dir"
prefd --set "$config_dir/moth.conf" audio replaygain album
prefd --get "$config_dir/moth.conf" audio replaygain
```

The editor does not automatically notify the daemon. Restart it or send
`RELOAD` where appropriate. Running `prefd` without arguments prints its
version.

For a running Linux daemon on its default socket, the following sends a
reload and prints the response. Adjust the path if you supplied `--socket`.

```sh
python3 - <<'PYTHON'
import os
import socket

runtime = os.environ.get("XDG_RUNTIME_DIR", "")
state = os.environ.get("XDG_STATE_HOME", "")
if os.path.isabs(runtime):
    directory = os.path.join(runtime, "thoughtcrime")
elif os.path.isabs(state):
    directory = os.path.join(state, "thoughtcrime")
else:
    directory = os.path.expanduser("~/.local/state/thoughtcrime")

with socket.socket(socket.AF_UNIX, socket.SOCK_STREAM) as client:
    client.connect(os.path.join(directory, "moth.sock"))
    with client.makefile("rwb") as stream:
        stream.write(b"HELLO\t1\n")
        stream.flush()
        print(stream.readline().decode().strip())
        stream.write(b"RELOAD\n")
        stream.flush()
        print(stream.readline().decode().strip())
PYTHON
```

An `OK` response includes the number of configuration warnings. Check the
daemon's log for the affected lines.

## Platform notes

### Windows

Extract the release archive to a writable location. Run `mom.exe` with
`--scan` and your music directory, then start `tpd.exe`, which starts
`moth.exe` from the same directory. Use quoted paths for directories
containing spaces. The player uses a local named pipe. Global media keys are
not implemented.

### PortMaster

Install the port archive using PortMaster and place music in
`ports/thoughtcrime/music/`. The launcher scans on first launch if no index
exists. After changing the music, rescan using the bundled `mom` executable
with the launcher's XDG state directory. For example, on an x64 device from
the port directory

```sh
XDG_STATE_HOME="$PWD/state" ./mom.x64 --scan "$PWD/music"
```

Use `mom.armhf` or `mom.aarch64` on the corresponding device. The launcher
writes `launch.log` in the port directory. Hardware audio, screen-off playback
and controller mappings still need device verification.

### Android

Open the app and select audio files through the document picker. Import copies
selected files into app-private storage and indexes the copies. Originals are
unchanged. The foreground media service supports background playback. Device
verification is still needed for playback, audio focus, headphone unplug and
media controls. There is no external daemon socket or general-purpose config
editor in the Android app.

### Development system image

The development image boots into a local testing environment. See
[Building](BUILD.md#system-image) for QEMU startup and display requirements.
