#!/bin/sh
set -e
cd "$(dirname "$0")"
F="-std=gnu11 -shared -fPIC -fvisibility=hidden"
gcc -std=gnu11 -O2 -Wall -Wextra -Wno-misleading-indentation host.c -o host -ldl
gcc $F -O0 -g -DSTEP=1  game.c -o v1.so
gcc $F -O0 -g -DSTEP=10 game.c -o v2.so
gcc $F -O0 -g -DSTEP=10 -DLAYOUT_SWAPPED game.c -o v3_swapped.so
gcc $F -O0 -g -DSTEP=10 -DLAYOUT_ADDED   game.c -o v4_added.so
head -c 6000 v1.so > broken.so
echo "== correctness"; ./host
echo "== edit-to-running latency, 21 runs each"
b(){ printf '%-34s ' "$1"; ./host bench "$2" | head -1; }
b "gcc -O0 -g small"         "gcc $F -O0 -g game.c -o game.so"
b "clang -O0 -g small"       "clang $F -O0 -g game.c -o game.so"
b "tcc -g small"             "tcc -shared -fPIC -g game.c -o game.so"
b "gcc -O0 -g 11k lines"     "gcc $F -O0 -g -DFAT_MODULE game.c -o game.so"
b "gcc -O0 -g 11k, mold"     "gcc $F -O0 -g -DFAT_MODULE -fuse-ld=mold game.c -o game.so"
b "clang -O0 -g 11k lines"   "clang $F -O0 -g -DFAT_MODULE game.c -o game.so"
b "tcc -g 11k lines"         "tcc -shared -fPIC -g -DFAT_MODULE game.c -o game.so"
if [ -n "$FULL" ]; then  # optimised builds of the large module, adds about five minutes
b "gcc -O2 11k lines"        "gcc $F -O2 -DFAT_MODULE game.c -o game.so"
b "clang -O2 11k lines"      "clang $F -O2 -DFAT_MODULE game.c -o game.so"
fi
rm -f live_*.so
