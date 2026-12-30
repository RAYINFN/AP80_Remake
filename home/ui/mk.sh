# builds libui.so -> libfbfast.so (name used by the start scripts)
cd /home/claude/ui || exit 1
C=$(dirname $(mipsel-linux-gnu-gcc -print-libgcc-file-name)); N="-march=mips32r2 -fno-stack-protector -U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0 -U_TIME_BITS -U_FILE_OFFSET_BITS"
F="-O2 $N -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -Wno-format-truncation -Wno-stringop-truncation -Wno-unused-but-set-variable -fno-math-errno -fno-strict-aliasing -fPIC -fvisibility=hidden"
mkdir -p o; [ "$(cat o/ux 2>/dev/null)" = "u$UX" ] || touch base.h; echo "u$UX" > o/ux; L=""; for f in base render movie glyph icons ui dialog ime shell home sys screen loop $(cat apps.lst); do L="$L o/$f.o"; ( [ o/$f.o -nt $f.c ] && [ -z "$(find . -maxdepth 1 -newer o/$f.o \( -name '*.h' -o -name 'back.c' -o -name 'notes.c' -o -name 'ime_words.c' \) | head -1)" ] ) || mipsel-linux-gnu-gcc $F $UX -c $f.c -o o/$f.o || exit 1; done
mipsel-linux-gnu-gcc $N -shared -nostdlib -Wl,--hash-style=sysv,-soname,libfbfast.so $L -Ldl -L../src/dl -lc $C/libgcc.a -o libfbfast.so 2>&1 | grep -v "shim_ioctl" | head -20; mipsel-linux-gnu-strip libfbfast.so; ls -la libfbfast.so | cut -c20-60
