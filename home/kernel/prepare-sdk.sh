# Sourced by the two kernel builds. Extract a clean SDK under $out.
rev=4f1a99e1a644dbc2b8d5cfa47e844decc5b690f0
repo=hx1056211238/ingenic-linux-kernel3.10.14-x1000-v6.0-20170428
archive=${ARCHIVE:-$out/x1000.tar.gz}
if [[ ! -f $archive ]]; then
    curl -fLsS --retry 2 "https://codeload.github.com/$repo/tar.gz/$rev" -o "$archive"
fi
echo "3b2a1bf08b0ae64a385443dbb0bb297d12b4a2924c10719174c01ebbb560b12a  $archive" | sha256sum -c -
mkdir src
tar xzf "$archive" -C src --strip-components=1
cd src
patch -p1 --fuzz=0 < "$here/ap80-cfs.patch"
python3 "$here/check-policy.py" "$PWD"
export ARCH=mips CROSS_COMPILE=mipsel-linux-gnu-
export HOSTCFLAGS="-O2 -fcommon -std=gnu89"
export KCFLAGS="-fno-pie -fno-stack-protector -std=gnu89 -fcommon -Wno-error -Wa,-mno-fix-loongson3-llsc"
gccver=$("${CROSS_COMPILE}gcc" -dumpversion | cut -d. -f1)
[[ $gccver == 14 ]] || { echo 'Expected GCC 14' >&2; exit 1; }
cp include/linux/compiler-gcc{5,14}.h
jobs=${JOBS:-5}
