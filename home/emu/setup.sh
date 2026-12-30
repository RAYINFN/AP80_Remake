#!/bin/bash
# Puts the emulated player together in /simt (in memory: run it again after every start of the computer). setup.sh orig: also /simo, the original interface
cd /home/claude/emu || exit 1; K="mipsel-linux-gnu-gcc -O2 -march=mips32r2 -fno-stack-protector -U_FORTIFY_SOURCE -fPIC -shared -nostdlib -fno-builtin-system -w -Wl,--hash-style=sysv"; C=$(dirname $(mipsel-linux-gnu-gcc -print-libgcc-file-name)); L="-Ldl -L/home/claude/src/dl -lc $C/libgcc.a"
mount -t binfmt_misc none /proc/sys/fs/binfmt_misc 2>/dev/null; [ -e /proc/sys/fs/binfmt_misc/mipsel ] || printf '%s' ':mipsel:M::\x7fELF\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x02\x00\x08\x00:\xff\xff\xff\xff\xff\xff\xff\x00\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff:/usr/bin/qemu-mipsel-static:F' > /proc/sys/fs/binfmt_misc/register
make_(){ S=$1; R=$2; mkdir -p $S; mountpoint -q $S || mount -t tmpfs none $S; [ -d $S/usr/bin ] && return; cp -a ../fw/rootfs/. $S/; rm -rf $S/usr; cp -a $R/usr $S/
  rm -f $S/dev/null $S/dev/zero $S/dev/urandom; mknod -m 666 $S/dev/null c 1 3; mknod -m 666 $S/dev/zero c 1 5; mknod -m 666 $S/dev/urandom c 1 9; mkdir -p $S/dev/shm $S/dev/input $S/mnt/sd_0 $S/data $S/sys $S/proc $S/tmp
  for f in reboot poweroff halt; do install -m 755 src/stub $S/sbin/$f; done; rm -f $S/dev/input/event0 $S/dev/input/event1 $S/dev/mem; mkfifo $S/dev/input/event0 $S/dev/input/event1; touch $S/dev/mmcblk0 $S/dev/mmcblk0p1
  mkdir -p $S/sys/class/backlight/pwm-backlight.0 $S/sys/class/android_usb/android0 $S/sys/class/power_supply/axp_battery; echo 120 > $S/sys/class/backlight/pwm-backlight.0/brightness; echo DISCONNECTED > $S/sys/class/android_usb/android0/state; echo mass_storage > $S/sys/class/android_usb/android0/functions
  $K -DTSNAME='"ft6x06_ts"' src/shim_cap.c -o $S/usr/lib/shim.so; for f in snd:snd.c uev:uev2.c tt:tt.c um:um.c; do $K -o $S/usr/lib/${f%%:*}.so src/${f#*:} $L; done; }
mkdir -p /tmp/wd; make_ /simt /home/claude/fw/new
if [ "$1" = orig ]; then make_ /simo /home/claude/fw/rootfs; cp ../fw/new/usr/bin/{wallpaper.sh,wallconv} /simo/usr/bin/; fi
ls /simt/usr/lib/{shim,snd,uev,tt,um}.so >/dev/null && echo ready
