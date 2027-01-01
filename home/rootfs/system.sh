#!/usr/bin/env bash
# Run from the private build directory after compiling BusyBox.
set -euo pipefail
umask 022
here=$(cd "$(dirname "$0")" && pwd)
home=$(dirname "$here")
repo=$(dirname "$home")
official="$repo/firmware/official/2.3"
(cd "$official" && sha256sum -c SHA256SUMS)
"${SEVENZIP:-7z}" x -oiso "$official/update.upt" UBOOT.BIN UIMAGE.BIN VERSION.TXT _GITIGNO >/dev/null
test ! -e iso/SYSTEM.UBI
mkdir root
mkdir -p root/{bin,sbin,lib,dev,media,mnt,proc,sys,tmp,data,root,firmware,home,opt,usr/{bin,sbin,lib,resource/ime},var/lib}
cp -a "$here/system/." root/
find root -type d -exec chmod 755 {} +
chmod 700 root/root
chmod 1777 root/tmp
find root -type f -exec chmod 644 {} +
chmod 600 root/etc/shadow
chmod 755 root/init root/etc/init.d/* root/usr/bin/*
(cd "$here/vendor" && sha256sum -c ../vendor.sha256)
while read -r hash file; do
    install -D -m 644 "$here/vendor/$file" "root/$file"
done <"$here/vendor.sha256"
chmod 755 root/bin/* root/usr/bin/* root/usr/sbin/* root/etc/usb/*
install -m 644 "$here/sysctl.conf" root/etc/
install -m 644 "$home/ime/pinyin.dat" root/usr/resource/ime/
install -m 644 "$home/bt5/apd/zh.tab" root/usr/resource/
install -m 755 "$home/src/lcd_tune.sh" root/usr/bin/
ln -s msyh.ttf root/usr/resource/fonts/default.otf
ln -s usbdebug.sh root/usr/bin/usbsh
ln -s /proc/mounts root/etc/mtab
ln -s tmp root/run
for d in log run tmp cache spool lock; do ln -s ../tmp "root/var/$d"; done
ln -s mkexfatfs root/bin/mkfs.exfat
for f in msdos vfat; do ln -s mkfs.fat "root/bin/mkfs.$f"; done
ln -s libfuse.so.2.9.4 root/lib/libfuse.so.2
ln -s libntfs-3g.so.86.0.0 root/lib/libntfs-3g.so.86
ln -s libz.so.1.2.8 root/usr/lib/libz.so.1
install -m 755 busybox-1.37.0/busybox root/bin/
qemu-mipsel root/bin/busybox --list-full >applets.txt
while read -r path; do
    [ ! -e "root/$path" ] || continue
    ln -sr root/bin/busybox "root/$path"
done <applets.txt
# Dynamic compatibility for board tools only. Never copy host libraries.
for lib in ld.so.1 libc.so.6 libdl.so.2 libpthread.so.0 librt.so.1 libm.so.6 libgcc_s.so.1; do
    path=$(mipsel-linux-gnu-gcc -print-file-name="$lib")
    readelf -h "$path" | grep -q 'Machine:.*MIPS'
    install -m 755 "$path" root/lib/
done
src="$home/src"
cc=(mipsel-linux-gnu-gcc -march=mips32r2 -O2 -ffp-contract=off -fno-math-errno -no-pie -Wl,--gc-sections)
if [[ -n ${AP80_SYSROOT:-} ]]; then cc+=("--sysroot=$AP80_SYSROOT"); fi
for name in lcdctl ap80oc; do
    "${cc[@]}" "$src/$name.c" -o "root/usr/bin/$name"
done
"${cc[@]}" -I"$src" -I"$src/ljb" -I"$src/ljt" "$home/ui/wallconv.c" \
    "$src/ljb/libjpeg.a" root/usr/lib/libz.so.1 -lm -o root/usr/bin/wallconv
mipsel-linux-gnu-strip root/usr/bin/{lcdctl,ap80oc,wallconv}
# The UI make script normally writes into /home/claude. Use a private
# copy and force a clean release build even when the checkout has objects.
mkdir ui
cp -a "$repo"/home/ui/*.{c,h,lst} "$repo"/home/ui/stb ui/
sed 's@^cd /home/claude/ui$@cd "$(dirname "$0")" || exit 1@' "$repo/home/ui/mk.sh" >ui/mk.sh
UX= bash ui/mk.sh
install -m 755 ui/ap80 root/usr/bin/ap80
mmcc -static -Os -Wall -Wextra -Werror -idirafter "$MIPS_UAPI" "$here/ap80-logo.c" -o ap80-logo
mipsel-linux-gnu-strip ap80-logo
install -m 755 ap80-logo root/usr/bin/ap80-logo
mmcc -static -Os -Wall -Wextra -Werror -Wl,--gc-sections "$here/ap80-watch.c" -o ap80-watch
mipsel-linux-gnu-strip ap80-watch
install -m 755 ap80-watch root/usr/bin/ap80-watch
# Compile the Bluetooth service from this checkout, using prepared codec
# dependencies read-only. No cached objects from the dependency tree.
bt="$repo/home/bt5"
deps=$(realpath "${AP80_BT_DEPS:-$bt}")
mkdir -p bt5/apbt
cp "$bt/audio_sched.h" bt5/
cp "$bt"/apbt/*.{c,h,sh} bt5/apbt/
for name in ff fdk src; do ln -s "$deps/$name" bt5/; done
for name in ldac ldacenc; do ln -s "$bt/$name" bt5/; done
M= ALL=1 bash bt5/apbt/mk.sh
install -m 755 bt5/apbt/apbt root/usr/bin/apbt
mkdir bt5/apd
cp "$bt"/apd/*.{c,h,sh,tab} bt5/apd/
bash bt5/apd/mk.sh
install -m 755 bt5/apd/apd root/usr/bin/
