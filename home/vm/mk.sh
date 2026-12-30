# mk.sh UBIFS ROOTPEBS TOTALPEBS
cd /home/claude/vm || exit 1; printf '[r]\nmode=ubi\nimage=%s\nvol_id=0\nvol_type=dynamic\nvol_name=rootfs\nvol_alignment=1\nvol_flags=autoresize\n' $1 > u.cfg; ubinize -o r.ubi -m 2048 -p 128KiB u.cfg && python3 -I mknand.py nand.img r.ubi $2 $3
