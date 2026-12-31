"""Apply the AP80 profile only to a fresh Buildroot target, never the input tree."""
from pathlib import Path
import re
import shutil
import subprocess
import sys

base, target = map(Path, sys.argv[1:])
if not (target / "THIS_IS_NOT_YOUR_ROOT_FILESYSTEM").is_file():
    sys.exit("expected a fresh Buildroot target")
(target / "THIS_IS_NOT_YOUR_ROOT_FILESYSTEM").unlink()

# Buildroot rsync normalizes permissions. Restore those of the verified device tree.
for src in base.rglob("*"):
    dst = target / src.relative_to(base)
    if not src.is_symlink():
        dst.chmod(src.stat().st_mode & 0o7777)

# Only timeout uses GNU coreutils; no boot, UI or recovery scripts invoke it.
# The base mke2fs lacks ext2fs, blkid, uuid, com_err and e2p. SD supports
# FAT, exFAT and NTFS. Keep UBI, raw NAND and factory recovery tools intact.
remove = """
bin/timeout bin/coreutils usr/bin/coreutils
bin/mke2fs bin/mkfs.ext2 bin/mkfs.ext3 bin/mkfs.ext4 bin/mkfs.ext4dev
usr/sbin/mkfs.jffs2 usr/lib/liblzo2.so usr/lib/liblzo2.so.2 usr/lib/liblzo2.so.2.0.0
usr/lib/libncurses.so usr/lib/libncurses.so.5 usr/lib/libncurses.so.5.9
etc/init.d/S50_card
"""
for name in remove.split():
    (target / name).unlink()


def change(name, old, new):
    path = target / name
    text = path.read_text()
    if text.count(old) != 1:
        sys.exit(f"unexpected base file {name}")
    path.write_text(text.replace(old, new))


# ap80.sh already mounts the card synchronously before backup restore.
change("usr/bin/ap80.sh", "        # waits until the one of S50_card is ready", "")
change("usr/bin/ap80.sh", "/usr/bin/fps_test.sh >/dev/null 2>&1 &",
       "if [ -f /mnt/sd_0/fps_test.txt ]; then /usr/bin/fps_test.sh >/dev/null 2>&1 & fi")
# Malta assigns mtd3 to the mounted root volume. Never probe a known
# root volume as a recovery image. Preserve the original fallback on hardware
# where the name attribute is absent.
change("usr/bin/upkeep.sh", "newrec() { dd if=/dev/mtd3", """newrec() {
    if [ -r /sys/class/mtd/mtd3/name ]; then
        read -r partition </sys/class/mtd/mtd3/name
        [ "$partition" != rootfs ] || return 1
    fi
    dd if=/dev/mtd3""")
change("etc/init.d/rcS", "/bin/mount -o remount,rw / # REMOUNT_ROOTFS_RW\n/bin/mount -a",
       "/bin/mount -a\n/bin/mount -o remount,rw / # REMOUNT_ROOTFS_RW")
change("etc/inittab", "::respawn:-/bin/sh", "::askfirst:-/bin/sh")
change("etc/init.d/rcS", "/bin/mkdir  /dev/pts", "/bin/mkdir -p /dev/pts")
change("etc/init.d/rcS", "/bin/mkdir  /dev/shm", "/bin/mkdir -p /dev/shm")
change("etc/init.d/S10mdev", "echo /sbin/mdev >/proc/sys/kernel/hotplug",
       "[ ! -e /proc/sys/kernel/hotplug ] || echo /sbin/mdev >/proc/sys/kernel/hotplug")
change("etc/init.d/S99__99__end", "echo clear > /proc/jz/reset/reset",
       "[ ! -e /proc/jz/reset/reset ] || echo clear > /proc/jz/reset/reset")
# Keep vendor metadata for the boot scripts and limit access to shadow.
(target / "etc/shadow").chmod(0o600)
shutil.copyfile(Path(__file__).with_name("sysctl.conf"), target / "etc/sysctl.conf")
startup = target / "usr/bin/ap80.sh"
prefix, marker, loop = startup.read_text().partition("n=0\nwhile :; do\n")
if not marker or "/usr/bin/ap80 2>/tmp/ap80.err" not in loop:
    sys.exit("unexpected UI startup script")
startup.write_text(prefix + "exec /usr/bin/ap80-watch\n")
(target / "etc/ap80_profile").write_text("phase1b\n")

# Resolve each ELF dependency in the device tree, not the build host.
count = 0
for path in target.rglob("*"):
    if path.is_symlink() or not path.is_file():
        continue
    with path.open("rb") as f:
        magic = f.read(4)
    if magic.startswith(b"#!"):
        with path.open("rb") as script:
            interpreter = script.readline()[2:].split()[0].decode()
        if not (target / interpreter.lstrip("/")).is_file():
            sys.exit(f"{path}: missing interpreter {interpreter}")
    if magic != b"\x7fELF":
        continue
    count += 1
    info = subprocess.check_output(["readelf", "-Wd", "-l", path], text=True)
    for lib in re.findall(r"\(NEEDED\).*?\[(.*?)\]", info):
        if not any((target / prefix / lib).is_file() for prefix in ("lib", "usr/lib")):
            sys.exit(f"{path}: missing {lib}")
    for loader in re.findall(r"Requesting program interpreter: (.*?)\]", info):
        if not (target / loader.lstrip("/")).is_file():
            sys.exit(f"{path}: missing {loader}")
print("ELF files audited:", count)
