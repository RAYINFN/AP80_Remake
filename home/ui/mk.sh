# builds ap80: the program that is the player's interface (static, musl)
cd /home/claude/ui
F="-Os -Wall -Wno-unused-function -Wno-unused-variable -Wno-misleading-indentation -Wno-format-truncation -Wno-stringop-truncation -Wno-unused-but-set-variable -Wno-stringop-overflow -fno-math-errno -fno-strict-aliasing -ffunction-sections -fdata-sections"
mkdir -p on; [ "$(cat on/ux 2>/dev/null)" = "u$UX" ] || touch base.h; echo "u$UX" > on/ux; L=""; bad=0
for f in base render movie glyph icons ui dialog ime shell task home sys screen lib old song loop $(cat apps.lst); do L="$L on/$f.o"; case $f in render|movie|glyph|screen) O=-O2;; *) O=;; esac
 ( [ on/$f.o -nt $f.c ] && [ -z "$(find . -maxdepth 1 -newer on/$f.o \( -name '*.h' -o -name "bt.c" -o -name 'ime_words.c' \) | head -1)" ] ) || mmcc $F $O $UX -c $f.c -o on/$f.o 2>on/$f.err || { bad=1; }; [ -s on/$f.err ] && grep -E "error|warning" on/$f.err | head -${E:-12} | cut -c1-230; done
[ $bad = 1 ] && exit 1
mmcc -static -Wl,--gc-sections -o ap80 $L -lpthread -lm || exit 1; cp ap80 on/ap80.full; mipsel-linux-gnu-strip ap80; ls -la ap80 | cut -c20-60
