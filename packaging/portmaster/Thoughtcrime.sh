#!/bin/bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
set -u
XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
if [ -d /opt/system/Tools/PortMaster ]; then
    controlfolder=/opt/system/Tools/PortMaster
elif [ -d /opt/tools/PortMaster ]; then
    controlfolder=/opt/tools/PortMaster
elif [ -d "$XDG_DATA_HOME/PortMaster" ]; then
    controlfolder="$XDG_DATA_HOME/PortMaster"
else
    controlfolder=/roms/ports/PortMaster
fi
source "$controlfolder/control.txt" || exit 1
[ ! -f "${controlfolder}/mod_${CFW_NAME:-}.txt" ] || source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls
GAMEDIR="/$directory/ports/thoughtcrime"
cd "$GAMEDIR" || exit 1
mkdir -p config state music
export XDG_CONFIG_HOME="$GAMEDIR/config"
export XDG_STATE_HOME="$GAMEDIR/state"
# The ports partition is often FAT, which cannot hold a socket.
export XDG_RUNTIME_DIR=/tmp/thoughtcrime
mkdir -p "$XDG_RUNTIME_DIR"
chmod 700 "$XDG_RUNTIME_DIR"
export SDL_GAMECONTROLLERCONFIG="${sdl_controllerconfig:-}"
exec >>"$GAMEDIR/launch.log" 2>&1
arch=${DEVICE_ARCH:-aarch64}
case "$arch" in
    aarch64|armhf|x64) ;;
    *) echo "Unsupported architecture: $arch"; exit 1 ;;
esac
daemon_pid=
cleanup() {
    if [ -n "$daemon_pid" ]; then
        "${GAMEDIR}/moth.$arch" --stop >/dev/null 2>&1 || true
        kill "$daemon_pid" 2>/dev/null || true
        wait "$daemon_pid" 2>/dev/null || true
    fi
    pm_finish
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
if [ ! -f "$XDG_STATE_HOME/thoughtcrime/current" ]; then
    echo "Scanning music in $GAMEDIR/music"
    "${GAMEDIR}/mom.$arch" --scan "$GAMEDIR/music" || exit 1
fi
"${GAMEDIR}/moth.$arch" --no-tray &
daemon_pid=$!
pm_platform_helper "$GAMEDIR/tpd.$arch"
"${GAMEDIR}/tpd.$arch" --size 640x480
