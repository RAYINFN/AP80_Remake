#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"
flags=(-std=gnu11 -D_GNU_SOURCE -O2 -Wall -Wno-misleading-indentation
       -Wno-unused-function -ffunction-sections -fdata-sections -I../ff/include)
if [[ -n ${MIPS_UAPI:-} ]]; then flags+=(-idirafter "$MIPS_UAPI"); fi
for name in apd card dec md5 scan; do
    mmcc "${flags[@]}" -c "$name.c" -o "$name.o"
done
mmcc -static -Wl,--gc-sections -o apd apd.o card.o dec.o md5.o scan.o \
    -L../ff/lib -lavformat -lavcodec -lswresample -lavutil -lm -lpthread
mipsel-linux-gnu-strip apd
ls -l apd
