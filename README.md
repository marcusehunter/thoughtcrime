<!-- SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0 -->
# Thoughtcrime

Thoughtcrime is a lightweight C11 music player. It separates library scanning,
audio playback and the player window into small programs.

| Program | Purpose |
| --- | --- |
| `mom` | Ministry of Metadata scans your music into a local library. |
| `moth` | Ministry of Truth, Heightened runs playback in the background. |
| `tpd` | Thought Police Department displays the player window. |
| `prefd` | Optional command-line editor for configuration files. |

Music is read without changing the original files. The desktop player uses a
local connection to control the daemon. Android uses an in-process native
player and imports selected files into private app storage.

## Get started

Build on Linux with Bash and rootless Podman. The first build downloads its
dependencies. Compilation runs in a Debian 13 container with networking
disabled. For host-native compilation use `./build deps` then `./build raw`.
`./build nix` uses the pinned Nix development environment.

```sh
./build --list
./build doctor
./build debian --arch x86_64
```

On a compatible Debian system, install the packages from
`dist/debian/x86_64/` using your package manager. For example, after checking
the filenames with `ls`, use `sudo apt install ./dist/debian/x86_64/*.deb`.
Install only the main package if you do not need `prefd`.

Once installed, scan your music and start the player.

```sh
mom --scan "$HOME/Music"
systemctl --user enable --now moth.service
tpd
```

The service command requires a systemd user session and the installed Linux
package. For a manual session, or on a system without systemd, run `moth` in
one terminal and `tpd` in another. Do not start a second daemon while the
service is running. See [Configuration and usage](docs/CONFIGURATION.md) for
paths, controls, rescanning and settings.

## Documentation

- [Building](docs/BUILD.md) covers prerequisites, targets, packaging and platform setup.
- [Configuration and usage](docs/CONFIGURATION.md) covers everyday operation and settings.
- [Verification](docs/TESTING.md) lists automated checks and remaining device checks.
- [Daemon API](docs/API.md) describes the local control protocol.
- [Library format](docs/LIBRARY_FORMAT.md) describes the on-disk index.
- [Specification](docs/SPEC.md) and [progress](docs/PROGRESS.md) track the design and implementation.

## License

Original Thoughtcrime code is licensed under **PolyForm Noncommercial 1.0.0**.
See [LICENSE.md](LICENSE.md) and [NOTICE](NOTICE). Third-party libraries retain
their own licenses in [third_party/licenses](third_party/licenses/). The embedded
fonts are exempt too; see [third_party/licenses-exempt](third_party/licenses-exempt/EXEMPT.md).
