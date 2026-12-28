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
| `HELLO` | `<version>` | `OK\t1\tmoth\t<app_version>` (or `ERR BAD_VERSION`) |
| `STATUS` | *(none)* | `OK\t<state>\t<track_idx>\t<pos_ms>\t<vol>\t<shuffle>\t<repeat>\t<lift>\t<focus>\t<private>` |
| `SUBSCRIBE` | `[events...]` | `OK` (enables `EV` pushes for this client) |
| `PLAY` | `[track_idx]` | `OK` (starts or resumes playback) |
| `PAUSE` | *(none)* | `OK` |
| `TOGGLE` | *(none)* | `OK` |
| `STOP` | *(none)* | `OK` |
| `NEXT` | *(none)* | `OK` |
| `PREV` | *(none)* | `OK` |
| `SEEK` | `<ms>` | `OK` (clamped/validated integer ms >= 0) |
| `VOLUME` | `<0..100>` | `OK\t<vol>` |
| `SHUFFLE` | `off\|album\|plain\|smart` | `OK\t<mode>` |
| `REPEAT` | `off\|one\|all` | `OK\t<mode>` |
| `QUEUE` | `add\t<idx>` \| `clear` \| `list` | `OK` (or list terminated by `.`) |
| `RATE` | `<track_id>\t<1..5>` | `OK` |
| `BLOCK` | `<track\|artist\|genre>\t<id>\t<today\|never>` | `OK` |
| `UNBLOCK` | `<track\|artist\|genre>\t<id>` | `OK` |
| `MOOD` | `<energy>\t<brightness>` \| `clear` | `OK` (`-1.0..1.0` floats) |
| `LIFT` | `match\|lift` | `OK\t<mode>` |
| `FOCUS` | `<0.5..5.0>` | `OK\t<focus>` |
| `PRIVATE` | `on\|off` | `OK\t<0\|1>` |
| `TOP` | `[block]` | `OK`, zero or more `item` lines, `.` |
| `WHY` | *(none)* | `OK`, factor lines, `.` |
| `RELOAD` | *(none)* | `OK\t<warnings_count>` (reloads `moth.conf`, `moods.conf`, library) |
| `QUIT` | *(none)* | `OK` (closes daemon cleanly after saving `state`) |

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
