#!/usr/bin/env bash
set -e
cd "$(dirname "$0")"
FF=../ff
E=../ldacenc/x
C=(mmcc -std=gnu11 -D_GNU_SOURCE -O2 -Wall -Wno-misleading-indentation
   -Wno-unused-function -Wno-format-truncation -ffunction-sections -fdata-sections
   -I"$FF/include" -I../src/mstorsjo_fdk-aac/cpp/libSYS/include)
if [[ -n ${MIPS_UAPI:-} ]]; then C+=(-idirafter "$MIPS_UAPI"); fi
objects=()
for f in ${M:-apbt out card dec enc src mgmt sdp avrcp}; do
    "${C[@]}" -c "$f.c" -o "$f.o"
    objects+=("$f.o")
done
for f in bit_allocation bit_reader huffCodes imdct utility spectrum libldacdec; do
    if [[ -n ${ALL:-} || ! -f l_$f.o || ../ldac/$f.c -nt l_$f.o ]]; then
        "${C[@]}" -DldacBT_free_handle=ldd_free -DldacBT_get_handle=ldd_get \
            -w -c "../ldac/$f.c" -o "l_$f.o"
    fi
    objects+=("l_$f.o")
done
if [[ -n ${ALL:-} || ! -f e_lib.o || ! -f e_bt.o || fastm.h -nt e_lib.o ]]; then
    "${C[@]}" -O3 -fno-math-errno -funroll-loops --param max-unroll-times=4 \
        -include "$PWD/fastm.h" -w -I"$E/inc" -c "$E/src/ldaclib.c" -o e_lib.o
    "${C[@]}" -w -I"$E/inc" -c "$E/src/ldacBT.c" -o e_bt.o
fi
if [[ -z ${M:-} ]]; then
    mmcc -static -Wl,--gc-sections -o apbt "${objects[@]}" e_lib.o e_bt.o \
        ../fdk/libfdkenc.a -L"$FF/lib" -lavcodec -lswresample -lavutil -lm -lpthread
    mipsel-linux-gnu-strip apbt
    ls -l apbt
fi
