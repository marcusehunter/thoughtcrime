# SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
FROM localhost/thoughtcrime-debian:12
RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates wget xz-utils bzip2 cpio rsync bc file git patch unzip \
    python3 perl gawk flex bison libssl-dev libelf-dev libncurses-dev \
    qemu-system-x86 && rm -rf /var/lib/apt/lists/*
WORKDIR /work
