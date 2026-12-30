# run.sh TESTS [NANDSIM ARGS] [SECONDS]  (nand.img, sd.img, shots.img stay between runs)
cd /home/claude/rec/vm || exit 1; rm -rf ird; mkdir -p ird/{bin,sbin,lib,usr/sbin,dev,proc,sys}; cp -a ../rd/lib/. ird/lib/; cp ../../fw/new/bin/busybox ird/bin/; cp -a ../../fw/new/lib/libm[.-]* ird/lib/ 2>/dev/null
for a in sh mount umount cat sed ls dd mkdir mkfifo ln echo chmod chown find md5sum sync sleep grep wc stat tr dmesg head free poweroff reboot insmod cp rm cut tail ps kill mknod usleep printf du df date tee uuidgen touch test awk mv tar chroot; do ln -sf busybox ird/bin/$a; done
for t in ubiattach ubimkvol ubidetach flash_erase nandwrite; do cp ../../fw/new/usr/sbin/$t ird/usr/sbin/; done
cp ../src/recovery ird/rec; cp init.sh ird/init2; cp ../../fw/new/usr/bin/upkeep.sh ird/; cp ../../k/l/drivers/mtd/nand/raw/nandsim.ko ird/; mipsel-linux-gnu-strip --strip-debug ird/nandsim.ko; echo "$2" >ird/ns; [ -f script ] && cp script ird/script && chmod 755 ird/script; [ -d extra ] && cp -a extra/. ird/; chmod 755 ird/init2 ird/rec
(cd ird; find . | cpio -o -H newc 2>/dev/null | gzip -1) > ird.gz
O=disable-legacy=on,disable-modern=off,vectors=0
timeout ${3:-400} qemu-system-mipsel -M malta -vga none -cpu 24Kf -m 128 -kernel ../../k/l/vmlinux -initrd ird.gz -append "console=ttyS0 nodsp mem=128M rdinit=/init2 t=$1" -drive id=d0,file=nand.img,format=raw,if=none,cache=unsafe -device virtio-blk-pci,drive=d0,addr=0x12,$O -drive id=d1,file=shots.img,format=raw,if=none,cache=unsafe -device virtio-blk-pci,drive=d1,addr=0x13,$O -drive id=d2,file=sd.img,format=raw,if=none,cache=unsafe -device virtio-blk-pci,drive=d2,addr=0x14,$O -serial file:con.log -display none -monitor none -nic none -no-reboot
grep -a -n "TEST" -A400 con.log | tr -d '\r' | cut -c1-190
