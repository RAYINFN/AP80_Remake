#!/bin/sh
# Shell on the USB serial port while the USB mode is "debug". Started by the player (sys.c); ends by itself when the mode changes.
A=${UD_A:-/sys/class/android_usb/android0}
N=ttyGS0
T=/dev/$N
P=/tmp/usbdebug.pid

if [ "${0##*/}" = usbsh ]; then
    export HOME=/root TERM=vt100 PATH=/bin:/sbin:/usr/bin:/usr/sbin PS1='AP80:\w# '
    stty sane rows 24 cols 80 2>/dev/null
    cd /
    echo
    echo "Hidizs AP80  4.2.2  $(uname -sr)"
    echo "root shell. Music: cat /tmp/apd.log   Bluetooth: cat /tmp/bt.log   Kernel: dmesg"
    echo
    [ -s /data/last_exit.log ] && echo "The player stopped unexpectedly before: cat /data/last_exit.log"
    exec /bin/sh -i
fi

[ -f $P ] && [ -d /proc/$(cat $P) ] && grep -q usbdebug /proc/$(cat $P)/cmdline && exit 0
echo $$ >$P
if [ ! -c $T ] && [ -f /sys/class/tty/$N/dev ]; then
    rm -f $T; mknod $T c $(tr ':' ' ' </sys/class/tty/$N/dev)
fi
n=0
while grep -q acm $A/functions; do
    # the port is opened when the connection has been up for two looks in a row, never while the computer is still setting it up;
    # nobody connected: no process that writes into the void
    if [ "$(cat $A/state)" = CONFIGURED ] && [ -c $T ]; then n=$((n+1)); else n=0; fi
    if [ $n -ge 3 ]; then
        # -w: starts to talk only after Enter was pressed at the other end
        # In the foreground, or Ctrl-C would do nothing. The player ends it with the number in the file.
        sh -c "echo \$\$ >/tmp/usbsh.pid; exec getty -n -w -L -l /usr/bin/usbsh 115200 $N vt100" </dev/null >/dev/null 2>&1
        rm -f /tmp/usbsh.pid; n=1
    fi
    sleep 1
done
rm -f $P
