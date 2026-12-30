#!/bin/sh
# LCD smoothness / anti-tearing setup, runs before hiby_player. SD card root, all optional:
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
echo "FBPRE=/usr/lib/libfbfast.so; export FBSYNC=$SYNC" >/tmp/lcd_env
if [ -f $SD/te_test.txt ]; then
    ( sleep 25; for i in 1 2 3; do /usr/bin/lcdctl probe 5 >>$OUT 2>&1; sleep 3; done; cp $OUT $SD/te_result.txt; sync ) &
fi
exit 0
