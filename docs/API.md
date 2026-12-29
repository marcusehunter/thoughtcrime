<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime Daemon API (`moth`)

Protocol version: `1`  
Encoding: UTF-8 lines terminated by `\n` (optional `\r` stripped).  
Fields: separated by a single tab (`\t`).  
Transport: owner-only Unix domain socket (Linux/PortMaster) or named pipe
(Windows). Android currently uses an in-process JNI bridge. Cardputer is
planned and has no implemented transport.
Maximum line length: `4096` bytes. Malformed or oversized lines return `ERR`.

## Framing

- **Success:** `OK` or `OK\t<field1>\t<field2>...`
- **Multi-line list:** `OK` followed by zero or more data lines, terminated by
  a line containing only `.`.
- **Error:** `ERR\t<code>\t<message>`
- **Async event:** `EV\t<type>\t<field1>...` (sent only to clients that ran
  `SUBSCRIBE`).

Error codes: `BAD_CMD`, `BAD_ARG`, `BAD_VERSION`, `NOT_FOUND`, `TOO_LONG`,
`INTERNAL`.

## Commands

| Command | Arguments | Response |
| --- | --- | --- |
| `HELLO` | `<version>` `[player]` | `OK\t1\tmoth\t<app_version>` (or `ERR BAD_VERSION`). `player` marks a player window, see `stop_with_player` |
| `STATUS` | *(none)* | `OK\t<state>\t<track_idx>\t<pos_ms>\t<vol>\t<shuffle>\t<repeat>\t<lift>\t<focus>\t<private>` |
| `SUBSCRIBE` | `[events...]` | `OK` (enables `EV` pushes for this client) |
| `PLAY` | `[track_idx]` | `OK` (starts or resumes playback) |
| `PAUSE` | *(none)* | `OK` |
| `TOGGLE` | *(none)* | `OK` |
| `STOP` | *(none)* | `OK` |
| `NEXT` | *(none)* | `OK\t<track_idx>`: the queue first, then what the shuffle mode picks. `ERR NOT_FOUND` at the end without repeat |
| `PREV` | *(none)* | `OK\t<track_idx>`: the track played before this one (the last 64 are remembered) |
| `SEEK` | `<ms>` | `OK` (clamped/validated integer ms >= 0) |
| `VOLUME` | `<0..100>` | `OK\t<vol>` |
| `SHUFFLE` | `off\|album\|plain\|smart` | `OK\t<mode>` |
| `REPEAT` | `off\|one\|all` | `OK\t<mode>` |
| `QUEUE` | `add\t<idx>` \| `remove\t<pos>` \| `clear` \| `list` | `OK` (with count for `add`/`remove`, or list terminated by `.`) |
| `RATE` | `<track_id>` `[1..5]` | `OK`; without stars, `OK\t<stars>` (0 if unrated) |
| `BLOCK` | `<track\|artist\|genre>\t<id>\t<today\|never>` | `OK` |
| `UNBLOCK` | `<track\|artist\|genre>\t<id>` | `OK` |
| `MOOD` | `<energy>\t<brightness>` \| `clear` \| *(none)* | `OK` (`-1.0..1.0` floats, forgotten after two hours); without arguments `OK\t<set>\t<energy>\t<brightness>` |
| `LIFT` | `match\|lift` | `OK\t<mode>` |
| `FOCUS` | `<0.5..5.0>` | `OK\t<focus>` |
| `PRIVATE` | `on\|off` | `OK\t<0\|1>` |
| `TOP` | `[block 0..11]` | `OK`, `block`, `smart_n`, `control_n`, `status`, then `genre`, `artist`, `album`, `track` indices or `empty`, `.` (default: the current block) |
| `WHY` | *(none)* | `OK`, factor lines, `.`. The smart-shuffle factors when the current track was picked by it, else `mode` and `focus` |
| `RELOAD` | *(none)* | `OK\t<warnings_count>` (reloads `moth.conf`, `moods.conf`, library) |
| `QUIT` | *(none)* | `OK` (closes daemon cleanly after saving `state`) |

## Running the daemon

`tpd` starts `moth` when none is running. By hand:

| Option | Effect |
| --- | --- |
| `--detach` | run in the background, logging to `<state>/moth.log` |
| `--stop` | ask the running daemon to save its state and exit |
| `--no-tray` | no tray icon this time |

`QUIT`, `--stop`, the tray's "Quit daemon", SIGINT, SIGTERM and SIGHUP all
save the state first. The tray needs a StatusNotifierItem host on Linux
(KDE, most panels; GNOME needs the AppIndicator extension) and is the
notification area on Windows. Without one the daemon runs as before.

## Events

Subscribed clients receive:
- `EV\tSTATE\t<playing|paused|stopped>`
- `EV\tVOLUME\t<0..100>`
- `EV\tSHUFFLE\t<mode>`
- `EV\tREPEAT\t<mode>`
- `EV\tMOOD\t<energy>\t<brightness>`
- `EV\tPRIVATE\t<0|1>`
- `EV\tRELOAD\t<warnings>`
- `EV\tQUIT`

## Configuration Files

Both files are optional UTF-8 INI files inside the config directory. Missing
files use built-in defaults. Bad lines are logged/reported and skipped without
preventing startup.

### `moth.conf`

```ini
[daemon]
tray = 1             # tray icon with play, next, previous, open and quit
stop_with_player = 0 # 1: exit when the last player window closes

[audio]
output_rate = 48000
ring_ms = 1000
replaygain = track   # track | album | off
preamp_db = 0.0
clip_prevent = 1

[shuffle]
default_mode = smart # off | album | plain | smart
focus = 2.0
```

### `moods.conf`

```ini
[points]
Jolly = 0.6, 0.7
Calm = -0.6, 0.4
Sad = -0.5, -0.6
Fierce = 0.8, -0.4

```

Named mood points are parsed into configuration. Per-track overrides are not currently supported. See [Configuration and usage](CONFIGURATION.md) for paths and setting ranges.
