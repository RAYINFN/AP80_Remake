#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
G=$(dirname "$(mipsel-linux-gnu-gcc -print-file-name=crt1.o)")
C=$(dirname "$(mipsel-linux-gnu-gcc -print-libgcc-file-name)")
L=${REC_LIB:-../rd/lib}
out=${REC_OUT:-.}
flags=(-march=mips32r2 -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -U_TIME_BITS -U_FILE_OFFSET_BITS)
if [[ -n ${AP80_SYSROOT:-} ]]; then flags+=("--sysroot=$AP80_SYSROOT"); fi
mipsel-linux-gnu-gcc -O2 "${flags[@]}" -Wall -Wno-unused-function -Wno-format-truncation -Wno-misleading-indentation \
    -fno-strict-aliasing -fno-pie -c "${REC_SRC:-recovery.c}" -o "$out/recovery.o"
mipsel-linux-gnu-gcc -no-pie -nostdlib -Wl,--gc-sections,--hash-style=sysv,-dynamic-linker,/lib/ld.so.1,-rpath-link,"$L" \
    -o "$out/recovery" "$G/crt1.o" "$G/crti.o" "$out/recovery.o" "$L/libpthread-2.16.so" \
    "$L/libc-2.16.so" "$L/ld-2.16.so" "$C/libgcc.a" "$G/crtn.o"
mipsel-linux-gnu-strip "$out/recovery"
mipsel-linux-gnu-readelf -d "$out/recovery" | grep NEEDED
