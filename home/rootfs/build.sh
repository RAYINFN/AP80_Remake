#!/usr/bin/env bash
# Run with a clean Buildroot 2025.02.6 source tree and a new work directory.
set -euo pipefail
umask 022
export LC_ALL=C
here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
br=$(realpath "${1:?Buildroot source directory}")
mkdir "${2:?new work directory}"
cd "$2"
work=$PWD
export AP80_SKELETON="$work/base"
base="$repo/firmware/experimental/audio-scheduling"
official="$repo/firmware/official/2.3"
for path in "$base" "$official"; do (cd "$path" && sha256sum -c SHA256SUMS); done
"${SEVENZIP:-7z}" x -oiso "$base/update.upt" >/dev/null
"${SEVENZIP:-7z}" x -ostock "$official/update.upt" UBOOT.BIN UIMAGE.BIN >/dev/null
for img in UBOOT.BIN UIMAGE.BIN; do cmp "stock/$img" "iso/$img"; done
python3 "$here/extract.py" -k -o base iso/SYSTEM.UBI
# Reject incomplete extraction of the pinned audio-scheduling 4b8edc2 tree.
test "$(find base -printf . | wc -c)" -eq 471
make -C "$br" O="$work/br" BR2_DEFCONFIG="$here/ap80_defconfig" defconfig >build.log
make -C "$work/br" skeleton-custom >>build.log
cp -a br/target root
# The UI make script normally writes into /home/claude. Use a private
# copy and force a clean release build even when the checkout has objects.
mkdir ui
cp -a "$repo"/home/ui/*.{c,h,lst} "$repo"/home/ui/stb ui/
sed 's@^cd /home/claude/ui$@cd "$(dirname "$0")" || exit 1@' "$repo/home/ui/mk.sh" >ui/mk.sh
UX= bash ui/mk.sh
install -m 755 ui/ap80 root/usr/bin/ap80
mmcc -static -Os -Wall -Wextra -Werror -Wl,--gc-sections "$here/ap80-watch.c" -o ap80-watch
mipsel-linux-gnu-strip ap80-watch
install -m 755 ap80-watch root/usr/bin/ap80-watch
# Compile the Bluetooth service from this checkout, using prepared codec
# dependencies read-only. No cached objects from the dependency tree.
bt="$repo/home/bt5"
deps=$(realpath "${AP80_BT_DEPS:-$bt}")
mkdir -p bt5/apbt
cp "$bt"/apbt/*.{c,h,sh} bt5/apbt/
for name in ff fdk src; do ln -s "$deps/$name" bt5/; done
for name in ldac ldacenc; do ln -s "$bt/$name" bt5/; done
M= ALL=1 bash bt5/apbt/mk.sh
install -m 755 bt5/apbt/apbt root/usr/bin/apbt
python3 "$here/trim.py" base root

# Never install on the host. Some unmapped user namespaces return EINVAL
# on chown even when fakeroot has recorded the correct virtual ownership.
"${FAKEROOT:-fakeroot}" bash -ec '
    test "$(id -u)" = 0
    chown -hR 1001:1001 root 2>chown.log || test -s chown.log
    test "$(find root -printf "%U:%G\n" | sort -u)" = 1001:1001
    mkfs.ubifs -r root -m 2048 -e 126976 -c 480 -x lzo -o system.ubifs'
mkdir pack
for name in uimage.bin uboot.bin version.txt modver.txt; do cp "iso/${name^^}" "pack/$name"; done
cp iso/_GITIGNO pack/.gitignore
cp system.ubifs pack/system.ubi
old=$(md5sum iso/SYSTEM.UBI | cut -d' ' -f1)
new=$(md5sum system.ubifs | cut -d' ' -f1)
grep -Fq "md5=$old" iso/UPDATE.TXT
sed "s/$old/$new/" iso/UPDATE.TXT >pack/update.txt
genisoimage -quiet -o candidate.upt pack
"${SEVENZIP:-7z}" x -ocheck candidate.upt >/dev/null
for img in UBOOT.BIN UIMAGE.BIN VERSION.TXT MODVER.TXT; do cmp "iso/$img" "check/$img"; done
cmp system.ubifs check/SYSTEM.UBI
grep -F "md5=$new" check/UPDATE.TXT
python3 "$here/extract.py" -k -o back check/SYSTEM.UBI
diff -rq --no-dereference root back
manifest(){ (cd "$1" && find . -printf '%p %y %m %l\n' | sort); }
manifest root >expected.txt
manifest back >actual.txt
diff expected.txt actual.txt
python3 "$here/check-libs.py" back
mv candidate.upt update.upt
sha256sum update.upt | tee SHA256SUMS
stat -c '%n %s bytes' iso/SYSTEM.UBI system.ubifs update.upt
