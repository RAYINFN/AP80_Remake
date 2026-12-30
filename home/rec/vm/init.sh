#!/bin/sh
export PATH=/bin:/sbin:/usr/sbin
mount -t devtmpfs d /dev; mount -t proc p /proc; mount -t sysfs s /sys
exec </dev/console >/dev/console 2>&1
T=$(sed 's/.* t=\([^ ]*\).*/\1/' /proc/cmdline)
insmod /nandsim.ko cache_file=/dev/vda first_id_byte=0xec second_id_byte=0xa1 third_id_byte=0x00 fourth_id_byte=0x15 parts=4,20,48,56,512,384 $(cat /ns 2>/dev/null)
echo "TEST $T"; cat /proc/mtd
mkdir -p /m /tmp /r2; ls /sys/block | tr "\n" " "; ls -la /dev/vd*
mountdata(){ ubiattach /dev/ubi_ctrl -m 5 -d 1 >/dev/null 2>&1; [ -d /sys/class/ubi/ubi1_0 ] || ubimkvol /dev/ubi1 -m -N data_vol; mount -t ubifs ubi1_0 /m; }
det(){ umount /m; ubidetach /dev/ubi_ctrl -m 5 >/dev/null 2>&1; }
root(){ ubiattach /dev/ubi_ctrl -m 4 -d 0 >/dev/null 2>&1; mount -t ubifs ubi0_0 /r2; }
droot(){ umount /r2; ubidetach /dev/ubi_ctrl -m 4 >/dev/null 2>&1; }
case $T in *prep*)
  mountdata; mkdir -p /m/files/music "/m/files/中文 目录/a very long folder name that goes on and on and on, longer than one hundred characters in total for the archive"
  dd if=/dev/urandom of=/m/files/music/a.flac bs=1024 count=9000 2>/dev/null; cp /bin/busybox "/m/files/中文 目录/a very long folder name that goes on and on and on, longer than one hundred characters in total for the archive/程序.bin"; ln -s music /m/files/link; echo x=1 >/m/user.ini; chmod 640 /m/user.ini; chown 5:7 /m/user.ini; : >/m/empty; dd if=/dev/urandom of=/m/files/b.bin bs=513 count=77 2>/dev/null
  (cd /m; find . -type f ! -name .sums -exec md5sum {} \; >.sums)
  root; mkdir -p /r2/var/lib/bluetooth/00:11/22; echo paired >/r2/var/lib/bluetooth/00:11/22/info; droot; det; sync;; esac
case $T in *mark*) mountdata; echo update >/m/.recovery; det;; esac
sysup(){ mkdir -p /data /mnt/sd_0 /usr/bin; ubiattach /dev/ubi_ctrl -m 5 -d 1 >/dev/null 2>&1; mount -t ubifs ubi1_0 /data; mount -t vfat /dev/mmcblk0 /mnt/sd_0; }
sysdown(){ umount /data; umount /mnt/sd_0; ubidetach /dev/ubi_ctrl -m 5 >/dev/null 2>&1; }
case $T in *chain*) mkdir -p /usr/bin; printf '#!/bin/sh\n' >/usr/bin/lcdctl; chmod 755 /usr/bin/lcdctl; mkdir -p /proc/jz 2>/dev/null; mkdir -p /var/lib/bluetooth; sysup; sh /upkeep.sh restore; ls /tmp | tr '\n' ' '; sh /upkeep.sh save 2>&1 | grep -v reset; echo "-- saved:"; ls -a /data /mnt/sd_0; sysdown;; esac
case $T in *cut*) (sleep 9; echo CUT; reboot -f) & ;; esac
case $T in *wreck*) flash_erase /dev/mtd4 0 0 >/dev/null 2>&1;; esac
dd if=/dev/zero of=/tmp/fb bs=1024 count=1350 2>/dev/null; mkfifo /tmp/ev
if [ -x /script ]; then sh /script & fi
( n=0; while [ $n -lt 60 ]; do sleep 2; dd if=/tmp/fb of=/dev/vdb bs=691200 seek=$n count=1 conv=notrunc 2>/dev/null; n=$((n+1)); done ) &
case $T in *old*) sh /old.sh;; *none*) ;; *) REC_TEST=1 REC_FB=/tmp/fb REC_IN=/tmp/ev /rec; echo "EXIT $?";; esac
sync; for i in 4 5; do ubidetach /dev/ubi_ctrl -m $i >/dev/null 2>&1; done; case $T in *lose*) flash_erase /dev/mtd5 0 0 >/dev/null 2>&1; ubiattach /dev/ubi_ctrl -m 5 -d 1 >/dev/null; ubimkvol /dev/ubi1 -m -N data_vol >/dev/null; ubidetach /dev/ubi_ctrl -m 5 >/dev/null; echo "-- data lost";; esac; case $T in *chain*) sysup; echo "-- back in the system"; ls -a /data /mnt/sd_0; sh /upkeep.sh restore; echo "-- restored"; ls -a /data /mnt/sd_0; sysdown;; esac; echo "== after"; for i in 0 2 3; do dd if=/dev/mtd$i bs=2048 2>/dev/null | md5sum; done
mountdata; ls /m/files >/dev/null 2>&1 && (cd /m; md5sum -c .sums | grep -v ": OK"; echo "sums checked $(wc -l <.sums)"; ls -lan . files); det
root; ls /r2 | tr '\n' ' '; cat /r2/var/lib/bluetooth/00:11/22/info; ls -la /r2/usr/bin/hiby_player; droot
mkdir -p /c; mount -t vfat /dev/mmcblk0 /c && { ls -la /c; cat /c/recovery_log.txt 2>/dev/null; umount /c; }; dmesg | grep -iE "ubi.*(error|warn)|ubifs.*error|oom|Kernel bug" | head; free; echo ALLDONE; sync; poweroff -f
