#!/bin/sh
# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
images=${1:-"$root/dist/os/x86_64"}
exec qemu-system-x86_64 -m 1024 -smp 2 \
    -kernel "$images/bzImage" \
    -drive "file=$images/rootfs.ext2,if=virtio,format=raw,snapshot=on" \
    -append "root=/dev/vda rw rootwait console=ttyS0" \
    -device virtio-vga -device ich9-intel-hda -device hda-duplex \
    -serial mon:stdio
