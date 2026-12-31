#!/usr/bin/env bash
# Fault injection only in a new scratch directory. Never pack this as a UPT.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
source_tree=$(realpath "${1:?build directory}/back")
mkdir "${2:?new scratch directory}"
cd "$2"
cp -a "$source_tree" test-root
rmdir test-root/data
touch test-root/data
mkfs.ubifs -r test-root -m 2048 -e 126976 -c 480 -x lzo -o failed-mount.ubifs
python3 "$here/boot-test.py" --expect-data-failure failed-mount.ubifs test-vm
