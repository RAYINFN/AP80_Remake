#!/usr/bin/env bash
# Build a complete AP80 userland in a new directory.
set -euo pipefail
umask 022
export LC_ALL=C
here=$(cd "$(dirname "$0")" && pwd)
python3 "$here/audit.py" root
# Never install on the host. Some unmapped user namespaces return EINVAL
# on chown even when fakeroot has recorded the correct virtual ownership.
"${FAKEROOT:-fakeroot}" bash -ec '
    test "$(id -u)" = 0
    chown -hR 0:0 root 2>chown.log || test -s chown.log
    test "$(find root -printf "%U:%G\n" | sort -u)" = 0:0
    mkfs.ubifs -r root -m 2048 -e 126976 -c 480 -x lzo -o system.ubifs'
mkdir pack
for name in uimage.bin uboot.bin version.txt; do cp "iso/${name^^}" "pack/$name"; done
cp root/etc/ap80_version pack/modver.txt
cp iso/_GITIGNO pack/.gitignore
cp system.ubifs pack/system.ubi
kernel=$(md5sum iso/UIMAGE.BIN | cut -d' ' -f1)
new=$(md5sum system.ubifs | cut -d' ' -f1)
cat >pack/update.txt <<EOF

kernel={
        name=kernel
        file_path=autoupdate/uimage.bin
        md5=$kernel
}

rootfs={
        name=rootfs
        full_upgrade=yes
        file_path=autoupdate/system.ubi
        md5=$new
}
EOF
# The stock updater calls the optional image section "splash". The name
# selects recovery, never the device-specific logo partition.
if [[ -n ${AP80_RECOVERY:-} ]]; then
    python3 "$here/../rec/verify.py" "$AP80_RECOVERY"
    cp "$AP80_RECOVERY" pack/recovery.bin
    rec_md5=$(md5sum pack/recovery.bin | cut -d' ' -f1)
    cat >> pack/update.txt <<EOF

splash={
        name=recovery
        file_path=autoupdate/recovery.bin
        md5=$rec_md5
}
EOF
fi
genisoimage -quiet -o candidate.upt pack
"${SEVENZIP:-7z}" x -ocheck candidate.upt >/dev/null
for img in UBOOT.BIN UIMAGE.BIN VERSION.TXT; do cmp "iso/$img" "check/$img"; done
cmp root/etc/ap80_version check/MODVER.TXT
cmp system.ubifs check/SYSTEM.UBI
cmp pack/update.txt check/UPDATE.TXT
if [[ -n ${AP80_RECOVERY:-} ]]; then cmp "$AP80_RECOVERY" check/RECOVERY.BIN; fi
grep -F "md5=$new" check/UPDATE.TXT
python3 "$here/extract.py" -k -o back check/SYSTEM.UBI
diff -rq --no-dereference root back
manifest(){ (cd "$1" && find . -printf '%p %y %m %l\n' | sort); }
manifest root >expected.txt
manifest back >actual.txt
diff expected.txt actual.txt
python3 "$here/check-libs.py" back
mv candidate.upt update.upt
sha256sum update.upt | tee SHA256SUMS
stat -c '%n %s bytes' system.ubifs update.upt
