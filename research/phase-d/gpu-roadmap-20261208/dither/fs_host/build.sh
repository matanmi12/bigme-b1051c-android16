#!/bin/sh
# Builds ../build/libfsref.dylib from the shim's own FS block (read-only extraction, markers checked).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=${1:-~/Desktop/Bigme/work/shim/hwcshim.cpp}
TMP=${TMPDIR:-/tmp}/fsref_build_$$; mkdir -p "$TMP"
a=$(grep -n '^typedef int32_t fs_v4' "$SRC" | cut -d: -f1)
b=$(grep -n '^static void smooth_strip_job' "$SRC" | cut -d: -f1)
[ -n "$a" ] && [ -n "$b" ] && [ "$a" -lt "$b" ] || { echo "markers missing"; exit 1; }
sed -n "${a},${b}p" "$SRC" > "$HERE/../build/fs_block.inc.tmp"
cp "$HERE/../build/fs_block.inc.tmp" "$TMP/fs_block.inc"; rm "$HERE/../build/fs_block.inc.tmp"
echo "extracted lines $a-$b of $SRC sha256 $(shasum -a 256 "$SRC" | cut -c1-16)" | tee "$HERE/../build/EXTRACT-INFO.txt"
clang++ -std=c++17 -O2 -ffp-contract=off -shared -fPIC -I"$TMP" -o "$HERE/../build/libfsref.dylib" "$HERE/fs_wrap.cpp"
echo built "$HERE/../build/libfsref.dylib"
