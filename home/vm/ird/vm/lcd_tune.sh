#!/bin/sh
[ -p /tmp/ev0 ] || mkfifo /tmp/ev0 /tmp/ev1
mkdir -p /dev/input; rm -f /dev/input/event0 /dev/input/event1; ln -s /tmp/ev0 /dev/input/event0; ln -s /tmp/ev1 /dev/input/event1
/media/agent hold &
echo "FBPRE='/usr/lib/libfbfast.so /media/ue.so /media/shim.so'; export FBSYNC=0" >/tmp/lcd_env
exit 0
