# The emulator: a tree at /s4 with the system out of fw/new; run.sh starts a program in it, ui.py plays a script of touches and takes pictures (/tmp/shots), fuzz.py SEED SECONDS touches at random.
# The card is /tmp/s4/mnt/sd_0, the internal storage /tmp/s4/data. After a build: cp ui/ap80 /s4/usr/bin/
F=/proc/sys/fs/binfmt_misc; [ -e $F/register ] || mount -t binfmt_misc none $F
[ -e $F/mipsel ] || printf '%s' ':mipsel:M::\x7fELF\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x02\x00\x08\x00:\xff\xff\xff\xff\xff\xff\xff\x00\xff\xff\xff\xff\xff\xff\xff\xff\xfe\xff\xff\xff:/usr/bin/qemu-mipsel-static:F' > $F/register
[ -e /s4/bin ] || { mkdir -p /s4; cp -a /home/claude/fw/new/. /s4/; mkdir -p /s4/{proc,sys,dev,tmp,data,mnt/sd_0}; mknod -m 666 /s4/dev/null c 1 3; mknod -m 666 /s4/dev/urandom c 1 9; for f in reboot poweroff halt; do rm -f /s4/sbin/$f; printf '#!/bin/sh\nexit 0\n' > /s4/sbin/$f; chmod 755 /s4/sbin/$f; done; }
mkdir -p /tmp/s4/{tmp,data,mnt/sd_0}; [ -n "$(ls /tmp/s4/mnt/sd_0)" ] || cp -r /home/claude/emu/music/. /tmp/s4/mnt/sd_0/; echo ready
