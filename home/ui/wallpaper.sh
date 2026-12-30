#!/bin/sh
# Picture of the home screen: 720 x 480, 16 bit, /data/wallpaper.565. The home screen shows it as soon as it is there.
#   wallpaper.sh              start of the player: make it if there is none yet
#   wallpaper.sh set FILE     from FILE (called by the file manager)
#   wallpaper.sh default      the picture that came with the system
# /tmp/wall.res = "ok" or the reason of a failure
BG=/usr/resource/litegui/theme1/launcher/bg.png
OUT=/data/wallpaper.565
RES=/tmp/wall.res
conv() { rm -f $OUT.tmp; if /usr/bin/wallconv "$1" $OUT.tmp 2>/tmp/wallpaper.log && [ -s $OUT.tmp ]; then mv -f $OUT.tmp $OUT; sync; return 0; fi; rm -f $OUT.tmp; return 1; }
done_() { echo "$1" >$RES.tmp; mv -f $RES.tmp $RES; }
case "$1" in
set|default)
    # short of memory: this one goes, not the player
    echo 1000 >/proc/self/oom_score_adj 2>/dev/null; rm -f $RES
    F="$2"; [ "$1" = default ] && F=$BG
    if conv "$F"; then done_ ok; else done_ "$(head -n 1 /tmp/wallpaper.log) "; fi ;;
*)  [ -s $OUT ] && exit 0
    ( if [ -s /data/wallpaper.png ]; then conv /data/wallpaper.png && rm -f /data/wallpaper.png; else conv $BG; fi ) & ;;
esac
exit 0
