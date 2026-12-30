# after a build: the emulator gets the new programs and resources
[ -d /simt/usr/bin ] || exit 0; cd /home/claude/fw/new/usr || exit 1; cp -a resource /simt/usr/; cp lib/libfbfast.so /simt/usr/lib/; cp bin/{hiby_player,wallpaper.sh,wallconv,lcdctl,usbdebug.sh,upkeep.sh,bt_enable,bt_name.sh} /simt/usr/bin/
