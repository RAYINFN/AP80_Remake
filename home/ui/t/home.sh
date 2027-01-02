#!/usr/bin/env bash
# Link the player navigation test with a completed rootfs UI build.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
objects=${1:?pass the build directory}/ui/on
work=$(mktemp -d)
trap 'rm -f "$work/loop.o" "$work/test"; rmdir "$work"' EXIT
mipsel-linux-gnu-objcopy --redefine-sym main=player_main "$objects/loop.o" "$work/loop.o"
set -- "$work/loop.o"
for obj in "$objects"/*.o; do
    case "${obj##*/}" in ui.o|home.o|loop.o) continue;; esac
    set -- "$@" "$obj"
done
mmcc -static -Os -ffunction-sections -fdata-sections -Wl,--gc-sections \
    "$here/home.c" "$@" -lpthread -lm -o "$work/test"
qemu-mipsel "$work/test"

set -- "$work/loop.o"
for obj in "$objects"/*.o; do
    case "${obj##*/}" in sys.o|loop.o|home.o) continue;; esac
    set -- "$@" "$obj"
done
mmcc -static -Os -ffunction-sections -fdata-sections -Wl,--gc-sections,--wrap=apd,--wrap=pw_go \
    "$here/device.c" "$@" -lpthread -lm -o "$work/test"
qemu-mipsel "$work/test"

mmcc -static -Os -ffunction-sections -fdata-sections -Wl,--gc-sections \
    "$here/touch.c" -o "$work/test"
qemu-mipsel "$work/test"
