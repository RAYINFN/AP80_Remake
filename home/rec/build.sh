#!/usr/bin/env bash
# Usage: bash rec/build.sh NEW_DIR [original-mtd3.bin]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
mkdir "${1:?new recovery output directory}"
out=$(realpath "$1")
src=${2:-$here/../../firmware/official/2.3/mtd3.bin}
echo "b48fb16c3d23b4aec4ecd1309f5cd665a4acf77a6629b4cc26310746f0ed70ff  $src" | sha256sum -c -
python3 "$here/src/rdlib.py" "$src" "$out/lib"
REC_LIB="$out/lib" REC_OUT="$out" bash "$here/src/mk.sh"
mmcc -static -Os -Wall -Wextra -Werror -idirafter "${MIPS_UAPI:?target Linux headers}" \
    -DAP80_RECOVERY_WRITER "$here/../rootfs/ap80-logo.c" -o "$out/logo-writer"
mipsel-linux-gnu-strip "$out/logo-writer"
export SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH:-1611112181}
python3 "$here/src/mkrec.py" "$src" "$out/recovery" "$out/lib" "$out/recovery.bin" "$out/logo-writer"
python3 "$here/verify.py" "$out/recovery.bin" "$src" "$out/recovery" "$out/logo-writer"
