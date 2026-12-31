#!/bin/sh
# Start of the player's own programs. ap80 is the interface; it starts apd (music) by itself, btctl starts apbt (Bluetooth).
killall ap80 apd >/dev/null 2>&1
/usr/bin/sdctl mount >/dev/null 2>&1
/usr/bin/lcd_tune.sh >/dev/null 2>&1
/usr/bin/upkeep.sh restore >/dev/null 2>&1
/usr/bin/wallpaper.sh >/dev/null 2>&1
if [ -f /mnt/sd_0/fps_test.txt ]; then /usr/bin/fps_test.sh >/dev/null 2>&1 & fi
exec /usr/bin/ap80-watch
