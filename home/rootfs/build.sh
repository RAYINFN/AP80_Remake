#!/usr/bin/env bash
# Build a complete AP80 userland in a new directory.
set -euo pipefail
umask 022
export LC_ALL=C
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1611112181}
here=$(cd "$(dirname "$0")" && pwd)
: "${MIPS_UAPI:?set to the target Linux include directory}"
mkdir "${1:?new output directory}"
cd "$1"
bash "$here/busybox.sh"
bash "$here/system.sh"
bash "$here/pack.sh"
