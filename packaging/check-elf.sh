#!/usr/bin/env bash
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
# Fails unless a Linux binary runs with glibc 2.30 and needs nothing beyond
# the C library: everything else is linked in or loaded only when present.
set -euo pipefail
bin=$1
max=$(readelf -V "$bin" | grep -oE 'GLIBC_[0-9]+\.[0-9]+(\.[0-9]+)?' | sort -uV | tail -n1 || true)
max=${max#GLIBC_}
max=${max:-0}
if [ "$(printf '%s\n2.30\n' "$max" | sort -V | tail -n1)" != 2.30 ]; then
    echo "ERROR: $bin requires glibc $max (> 2.30)" >&2
    exit 1
fi
needed=$(readelf -d "$bin" | sed -n 's/.*(NEEDED).*\[\(.*\)\]/\1/p')
for lib in $needed; do
    case "$lib" in
        libc.so.6|libm.so.6|libdl.so.2|libpthread.so.0|librt.so.1|ld-linux*) ;;
        *) echo "ERROR: $bin needs $lib" >&2; exit 1 ;;
    esac
done
echo "$bin: glibc $max; needs $(echo $needed)"
