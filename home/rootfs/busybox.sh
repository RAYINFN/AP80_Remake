#!/usr/bin/env bash
# Build in a fresh directory, without installing target files on the host.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
archive=busybox-1.37.0.tar.bz2
(cd "$here" && echo "3311dff32e746499f4df0d5df04d7eb396382d7e108bb9250e7b519b837043a4  $archive" | sha256sum -c -)
tar xf "$here/$archive"
cd busybox-1.37.0
cp "$here/busybox.config" .config
make oldconfig </dev/null >config.log
make -j"${JOBS:-4}" CROSS_COMPILE=mipsel-linux-gnu- CC=mmcc \
    "EXTRA_CFLAGS=-idirafter ${MIPS_UAPI:?target Linux headers}" >compile.log 2>&1 || {
    tail -40 compile.log >&2
    exit 1
}
