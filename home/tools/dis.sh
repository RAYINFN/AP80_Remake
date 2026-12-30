#!/bin/bash
# the player as assembler text, for tools/ref.py: dis.sh  -> /tmp/new.dis
mipsel-linux-gnu-objdump -d --no-show-raw-insn -M no-aliases ${1:-/home/claude/fw/new/usr/bin/hiby_player} | sed -nE 's/^ *([0-9a-f]+):\t([^ \t<]+)[ \t]*([^ <]*).*/\1:  \2 \3/p' > /tmp/new.dis; wc -l /tmp/new.dis
