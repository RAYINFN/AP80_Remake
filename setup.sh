#!/bin/bash
# setup.sh OFFICIAL_update.upt PINGFANG_FOLDER [RECOVERY_IMAGE]
# Installs what the environment needs, puts it to /home/claude (the scripts use this path) and makes the system out of the official one.  Ubuntu 24.04, as root.
set -e
[ "$(id -u)" = 0 ] || { echo "请用 root 运行 / please run as root (sudo)"; exit 1; }
U=$1; P=$2; R=$3
[ -f "$U" ] && [ -f "$P/PingFang-Medium.ttf" ] && [ -f "$P/PingFang-Bold.ttf" ] && { [ -z "$R" ] || [ -f "$R" ]; } || { sed -n 2p "$0"; echo "见 README.md / see README.en.md"; exit 1; }
U=$(realpath "$U"); P=$(realpath "$P"); R=${R:+$(realpath "$R")}; cd "$(dirname "$0")"
if [ -e /home/claude/ui ]; then echo "/home/claude 已有内容，没有覆盖。请先移走它。 / /home/claude is in use, nothing was overwritten. Please move it away first."; exit 1; fi
if [ -z "$SKIP_APT" ]; then
  apt-get update
  apt-get install -y gcc-mipsel-linux-gnu binutils-mipsel-linux-gnu libc6-dev-mipsel-cross qemu-user-static qemu-system-mips mtd-utils genisoimage p7zip-full librsvg2-bin mtools dosfstools cpio xz-utils zstd python3 python3-pip
  pip3 install --break-system-packages pillow numpy fonttools ubi-reader
fi
mkdir -p /home/claude /tmp/wd; cp -a home/. /home/claude/; chown -R root:root /home/claude
bash /home/claude/fw/prepare.sh "$U" "$P" ${R:+"$R"}
bash /home/claude/vm/images.sh
bash /home/claude/emu/setup.sh
echo "完成 / done"
