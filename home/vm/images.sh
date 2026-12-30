# images.sh: empty flash, card and picture images for both machines (vm/ and rec/vm/)
export LC_ALL=C.UTF-8; cd /home/claude/vm || exit 1; truncate -s 200M shots.img; rm -f sd.img; truncate -s 256M sd.img; mkfs.vfat sd.img >/dev/null; for f in ../emu/music/*; do mcopy -s -i sd.img "$f" ::/; done
cd ../rec/vm; truncate -s 80M shots.img; rm -f sd.img; truncate -s 200M sd.img; mkfs.vfat -F 32 sd.img >/dev/null
[ -f ../mtd3.bin ] || exit 0
# a chip with the original firmware on it
printf '[r]\nmode=ubi\nimage=../../fw/iso/SYSTEM.UBI\nvol_id=0\nvol_type=dynamic\nvol_name=rootfs\nvol_alignment=1\nvol_flags=autoresize\n' > u.cfg; ubinize -o r.ubi -m 2048 -p 128KiB u.cfg 2>/dev/null; python3 -I nand.py nand0.img ../../fw/iso/UBOOT.BIN ../../fw/iso/UIMAGE.BIN ../mtd3.bin r.ubi; rm r.ubi u.cfg; ls -la nand0.img
