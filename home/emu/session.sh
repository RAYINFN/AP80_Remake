# session.sh SECONDS DRIVER   (called by run.sh inside new name spaces: nothing of it is left afterwards)
S=/simt; mount -t proc proc $S/proc; mount -t tmpfs -o size=200m none $S/tmp; mount -t tmpfs -o size=100m none $S/mnt/sd_0; mount -t tmpfs none $S/data; [ -f /tmp/light ] && touch $S/data/ap80_light
cp -r music/. $S/mnt/sd_0/; cp wallpaper.jpg $S/mnt/sd_0/
exec 8<>$S/dev/input/event0 9<>$S/dev/input/event1; chroot $S /usr/bin/wallpaper.sh; mount -o remount,ro $S/proc
J="setpriv --bounding-set -sys_boot,-sys_admin,-sys_time,-sys_rawio,-sys_module,-mknod,-net_admin --inh-caps -all chroot $S /bin/busybox env -i QEMU_CPU=XBurstR2 PATH=/bin:/sbin:/usr/bin:/usr/sbin"
( cd /; exec timeout -s KILL $1 $J LD_PRELOAD=/usr/lib/um.so /usr/bin/sys_server ) >/tmp/ss.log 2>&1 &
sleep .5
( cd /; exec timeout -s KILL $1 $J FBSYNC=0 LD_PRELOAD="$FBFL" /usr/bin/hiby_player ) >/tmp/p.log 2>&1 &
P=$!; python3 -I $2 $S/dev/input/event0; wait $P
