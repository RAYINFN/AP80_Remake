#!/bin/sh
# LCD smoothness / anti-tearing setup, runs before the interface. SD card root, all optional:
#   lcd_line.txt  panel sync line 0..359 (default 185, 0 = stock)
#   lcd_sync.txt  strict mode: never draw while a frame is being sent (steadier, lower frame rate)
#   te_test.txt   write timing diagnostics to te_result.txt
SD=/mnt/sd_0
OUT=/tmp/te_result.txt
LINE=185
SYNC=0
if [ -f $SD/lcd_line.txt ]; then
    LINE=$(tr -cd '0-9\n' <$SD/lcd_line.txt | head -n 1)
    [ -n "$LINE" ] || LINE=185
fi
[ -f $SD/lcd_sync.txt ] && SYNC=1
rm -f /data/lcd_try /data/te_try /data/lcd_cfg /data/lcd_line
echo "line $LINE sync $SYNC" >$OUT
/usr/bin/lcdctl kernel >>$OUT 2>&1
/usr/bin/lcdctl touch >>$OUT 2>&1
/usr/bin/lcdctl set 0 $LINE >>$OUT 2>&1
# The quick way to the screen needs a change in the kernel's memory. If the first start with it does not get through, it is not used again.
#   lcd_slow.txt on the SD card: without it
F=/data/ap80_fast
if [ -f $SD/lcd_slow.txt ] || [ -f ${F}_bad ]; then
    echo "quick screen off" >>$OUT
elif [ -f ${F}_try ]; then
    mv ${F}_try ${F}_bad; sync
    echo "quick screen did not get through, off" >>$OUT
else
    [ -f ${F}_ok ] || { echo 1 >${F}_try; sync; }
    /usr/bin/lcdctl fast >>$OUT 2>&1 || rm -f ${F}_try
fi
if [ -f $SD/te_test.txt ]; then
    ( sleep 25; for i in 1 2 3; do /usr/bin/lcdctl probe 5 >>$OUT 2>&1; sleep 3; done; cp $OUT $SD/te_result.txt; sync ) &
fi
exit 0
