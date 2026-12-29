#!/usr/bin/env bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Compiles with zig cc against glibc 2.30, so binaries run on older systems
# than the Debian 13 build image. Usage:
#   zig-build.sh <x86_64|arm64|arm> <source-dir> <build-dir> [cmake args...]
set -euo pipefail
arch=$1
src=$2
out=$3
shift 3
case "$arch" in
    x86_64) target=x86_64-linux-gnu.2.30; cpu=x86_64; triplet=x86_64-linux-gnu ;;
    arm64) target=aarch64-linux-gnu.2.30; cpu=aarch64; triplet=aarch64-linux-gnu ;;
    arm) target=arm-linux-gnueabihf.2.30; cpu=arm; triplet=arm-linux-gnueabihf ;;
    x86) target=x86-linux-gnu.2.30; cpu=i686; triplet=i386-linux-gnu ;;
    *) echo "unsupported architecture: $arch" >&2; exit 1 ;;
esac
zig=${TC_ZIG:-zig}
tools=$(mktemp -d)
export ZIG_GLOBAL_CACHE_DIR=${ZIG_GLOBAL_CACHE_DIR:-$tools/cache}
export ZIG_LOCAL_CACHE_DIR=$ZIG_GLOBAL_CACHE_DIR
printf '#!/bin/sh\nexec %s cc -target %s "$@"\n' "$zig" "$target" >"$tools/cc"
printf '#!/bin/sh\nexec %s c++ -target %s "$@"\n' "$zig" "$target" >"$tools/c++"
printf '#!/bin/sh\nexec %s ar "$@"\n' "$zig" >"$tools/ar"
printf '#!/bin/sh\nexec %s ranlib "$@"\n' "$zig" >"$tools/ranlib"
chmod +x "$tools/cc" "$tools/c++" "$tools/ar" "$tools/ranlib"

# zig brings libc and kernel headers. SDL also needs the headers of what it
# loads at run time, copied apart so that Debian's libc headers stay out.
inc=$tools/include
mkdir -p "$inc"
for h in X11 xcb alsa pulse wayland-client.h wayland-client-core.h \
    wayland-client-protocol.h wayland-cursor.h wayland-egl.h wayland-egl-core.h \
    wayland-egl-backend.h wayland-util.h wayland-version.h xkbcommon \
    libdrm drm xf86drm.h xf86drmMode.h gbm.h EGL GLES2 KHR; do
    [ ! -e "/usr/include/$h" ] || cp -a "/usr/include/$h" "$inc/"
done

# SDL finds KMSDRM and Wayland through pkg-config, which the Nix shell lacks,
# so use the image's. It must never answer with -I/usr/include (CMake asks it
# to): Debian's libc headers would then shadow zig's.
printf '%s\n' '#!/bin/sh' 'unset PKG_CONFIG_ALLOW_SYSTEM_CFLAGS' \
    'exec /usr/bin/pkg-config "$@"' >"$tools/pkg-config"
chmod +x "$tools/pkg-config"
export PKG_CONFIG_LIBDIR="/usr/lib/${triplet}/pkgconfig:/usr/share/pkgconfig"

# Sonames are the same on every architecture, so the target's multiarch
# directory tells SDL what to dlopen and keeps try_compile checks valid.
cmake -S "$src" -B "$out" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR="$cpu" \
    -DCMAKE_C_COMPILER="$tools/cc" -DCMAKE_CXX_COMPILER="$tools/c++" \
    -DCMAKE_AR="$tools/ar" \
    -DCMAKE_RANLIB="$tools/ranlib" -DCMAKE_EXE_LINKER_FLAGS=-s \
    -DCMAKE_C_FLAGS="-idirafter $inc -idirafter $inc/libdrm" \
    -DPKG_CONFIG_EXECUTABLE="$tools/pkg-config" \
    -DCMAKE_LIBRARY_PATH="/usr/lib/${triplet}" \
    -DCMAKE_INCLUDE_PATH="$inc;$inc/libdrm" -DX_INCLUDEDIR="$inc" "$@"
cmake --build "$out" --parallel
