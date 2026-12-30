#!/bin/bash
# prepare.sh OFFICIAL_update.upt PINGFANG_FOLDER [RECOVERY_IMAGE]
# Makes what is not in the repository out of files that you bring yourself: the official system, the changed system (fw/new) and the fonts.
set -e
U=$(realpath "$1"); P=$(realpath "$2"); R=${3:+$(realpath "$3")}; cd /home/claude/fw
sum(){ md5sum "$1" | cut -c1-32; }
mkdir -p iso; 7z x -y -oiso "$U" >/dev/null
[ "$(sum iso/SYSTEM.UBI)" = 2bc83d1ec0a10e158154f57aa4223931 ] || { echo "不是 2021-01-20 的官方更新包 / not the official package of 20 January 2021"; exit 1; }
echo "system ..."; rm -rf rootfs new; ubireader_extract_files -k -o rootfs iso/SYSTEM.UBI >/dev/null
tar --sort=name --mtime=@0 --numeric-owner --owner=1001 --group=1001 --format=gnu --hard-dereference -C rootfs -cf old.tar .
[ "$(sum old.tar)" = 7247525e35e5ef6cdcceacceaf28258e ] || { echo "官方系统解包结果不一致，请检查 ubi-reader 版本 / the official system was unpacked differently, check the version of ubi-reader"; exit 1; }
zstd -q -d -f --long=27 --memory=512MB --patch-from=old.tar system.zst -o new.tar; mkdir new; tar --numeric-owner -xpf new.tar -C new; rm old.tar new.tar
ln -sfn /proc/mounts new/etc/mtab; ln -sfn /usr/share/terminfo new/usr/lib/terminfo; chown -h 1001:1001 new/etc/mtab new/usr/lib/terminfo
echo "fonts ..."; mkdir -p /tmp/ap80fonts; python3 ../fonts/mkfont.py "$P" rootfs/usr/resource/fonts/msyh.ttf /tmp/ap80fonts >/dev/null
install -o 1001 -g 1001 -m 744 /tmp/ap80fonts/msyh.ttf /tmp/ap80fonts/bold.ttf new/usr/resource/fonts/
if [ -n "$R" ]; then echo "recovery ..."; cp "$R" ../rec/mtd3.bin; cd ../rec/src; python3 rdlib.py ../mtd3.bin ../rd/lib; bash mk.sh >/dev/null; python3 mkrec.py ../mtd3.bin recovery ../rd/lib ../recovery.bin; fi
