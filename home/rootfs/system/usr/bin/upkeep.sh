#!/bin/sh
# Keeps the internal storage over a system update (the updater formats it).
#   upkeep.sh save      called by the player instead of the plain jump into the updater
#   upkeep.sh restore   start of the system, before the player
# The recovery of this system (AP80-Recovery) leaves the internal storage alone and makes its own copy, so the one made here is needed only
# with the old updater, and once more before the first update with the new one: /data/.rec_safe = seen that the data came through.
# /tmp/upkeep.skip = the user agreed to leave the files of the internal storage out
SD=/mnt/sd_0
B=$SD/.ap80_backup
KEY=/data/.upkeep
T="$B/data.tar"

newrec() {
    if [ -r /sys/class/mtd/mtd3/name ]; then
        read -r partition </sys/class/mtd/mtd3/name
        [ "$partition" != rootfs ] || return 1
    fi
    dd if=/dev/mtd3 bs=2048 count=1 2>/dev/null | head -c 64 | grep -q AP80-Recovery; }
on_sd() { grep -q " $SD " /proc/mounts; }
num() { case "$1" in ''|*[!0-9]*) echo 0 ;; *) echo "$1" ;; esac; }

save() {
    rm -rf $B
    on_sd || return 1
    ID=$(cat /proc/sys/kernel/random/uuid 2>/dev/null)
    [ -n "$ID" ] || ID=$(date +%s)
    X=
    if [ -f /tmp/upkeep.skip ]; then X=data/files; NEED=8192
    else NEED=$(( $(num "$(du -sk /data | cut -f1)") + 4096 )); fi
    FREE=$(num "$(df -k $SD | awk 'END{print $(NF-2)}')")
    [ $FREE -gt $NEED ] || return 1
    mkdir -p $B && echo "$ID" >$KEY || return 1
    L=data; [ -d /var/lib/bluetooth ] && L="data var/lib/bluetooth"
    if [ -n "$X" ]; then tar -cf $T -C / --exclude $X $L; else tar -cf $T -C / $L; fi || return 1
    M=$(md5sum $T | cut -c1-32); sync
    echo "$ID $M" >$B/ok && sync
}

# at this time the system may not have mounted the card yet: look at it in a place of our own
card() {
    on_sd && return 0
    mkdir -p /tmp/upk
    for i in 1 2 3; do
        [ -d /sys/block/mmcblk0 ] || return 1
        for d in /dev/mmcblk0p1 /dev/mmcblk0; do
            [ -b $d ] || continue
            if mount -t vfat,exfat,ntfs $d /tmp/upk 2>/dev/null || ntfs-3g $d /tmp/upk 2>/dev/null; then OWN=1; B=/tmp/upk/.ap80_backup; T=$B/data.tar; return 0; fi
        done
        sleep 1
    done
    return 1
}

restore() {
    newrec && : >/tmp/recnew
    rm -f /data/.recovery
    [ -f /data/user.ini -o -f /data/ap80_set ] && NEW=0 || NEW=1
    [ $NEW = 1 ] || [ -f $KEY ] || return
    OWN=0; card || return
    look
    sync; [ $OWN = 1 ] && umount /tmp/upk
}

look() {
    [ -d $B ] || return
    [ -f $B/ok ] || { rm -rf $B; return; }
    read ID M <$B/ok
    if [ -f $KEY ] && [ "$(cat $KEY)" = "$ID" ]; then      # the update left the data alone, or never took place
        [ -f /data/.rec_try ] && mv /data/.rec_try /data/.rec_safe
        [ -d /var/lib/bluetooth ] || tar -xf $T -C / var/lib/bluetooth 2>/dev/null
        rm -rf $B; rm -f $KEY; sync; return
    fi
    # one unsuccessful try is enough, the backup stays on the card
    [ -f $B/tried ] && return
    [ $NEW = 1 ] || return
    # Keep the static boot image while restoring the backup.
    if [ "$(md5sum $T | cut -c1-32)" = "$M" ] && tar -xf $T -C /; then rm -f $KEY; sync; rm -rf $B; else echo 1 >$B/tried; fi
    sync
}

case "$1" in
save)
    rm -f /data/.upkeep_fail
    /usr/bin/lcdctl spin & P=$!
    if newrec; then
        if [ ! -f /data/.rec_safe ]; then
            : >/data/.rec_try
            save || { rm -rf $B; rm -f $KEY; }
        fi
        echo update >/data/.recovery; sync       # the recovery starts the update without asking
        echo recovery >/proc/jz/reset/reset; sleep 8; kill $P; exit 0
    fi
    if save; then echo recovery >/proc/jz/reset/reset; sleep 8; kill $P; exit 0; fi
    # nothing is lost: no update, ordinary restart, the player tells the reason
    rm -rf $B; rm -f $KEY; echo 1 >/data/.upkeep_fail; sync; reboot ;;
restore) restore ;;
esac
exit 0
