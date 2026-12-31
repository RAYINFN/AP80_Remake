#!/bin/bash
# Fetches and builds what ap80, apd and apbt are linked with: musl (C library), FFmpeg (decoders), fdk-aac (AAC encoder). Needs git, make, gcc-mipsel-linux-gnu, g++-12-mipsel-linux-gnu
set -e; mkdir -p /home/claude/bt5/src; cd /home/claude/bt5/src
get(){ [ -d $1 ] || { git clone -q $2 $1; git -C $1 checkout -q $3; }; }
get musl https://github.com/kraj/musl.git 77eea77896d23fe8fb8455c5057d349267974a4f
get ffmpeg https://github.com/FFmpeg/FFmpeg.git b08d7969c550a804a59511c7b83f2dd8cc0499b8
get mstorsjo_fdk-aac https://github.com/mstorsjo/fdk-aac.git ec82feb39662ac77e24ee9b324d5962e91bc79c5
if [ ! -x /opt/musl-mipsel/bin/musl-gcc ]; then ( cd musl; CC=mipsel-linux-gnu-gcc CROSS_COMPILE=mipsel-linux-gnu- CFLAGS="-O2 -march=mips32r2" ./configure --prefix=/opt/musl-mipsel --target=mipsel-linux-musl --disable-shared --enable-wrapper=gcc >/dev/null; make -j8 >/dev/null; make install >/dev/null ); fi
printf '#!/bin/sh\nexec /opt/musl-mipsel/bin/musl-gcc -march=mips32r2 -ffp-contract=off "$@"\n' > /usr/local/bin/mmcc; chmod 755 /usr/local/bin/mmcc
bash ../ff.sh; bash ../fdk/mk.sh; bash ../apd/mk.sh; ALL=1 bash ../apbt/mk.sh
