#!/bin/sh
# Builds Lua 5.5.1 and runs the script host tests. Linux. LUA_SRC=<clone of github.com/lua/lua at v5.5.1> skips the download.
set -e
cd "$(dirname "$0")"; B=${BUILD_DIR:-$PWD/build}; mkdir -p "$B"; SRC=${LUA_SRC:-$B/lua}
[ -d "$SRC" ] || git clone -q --depth 1 -b v5.5.1 https://github.com/lua/lua "$SRC"
W="-std=c17 -ffp-contract=off -I$SRC"
GOLD=$(cat golden.txt)
for cc in "gcc -O2" "gcc -O0" "clang -O3 -mavx2 -mfma" "gcc -O1 -g -fsanitize=address,undefined"; do
  command -v ${cc%% *} >/dev/null || { echo "skipping $cc"; continue; }
  $cc $W -DMAKE_LIB "-Dl_randomizePivot(L)=0" -c "$SRC/onelua.c" -o "$B/lua.o"
  $cc $W -Wall -Wextra qge_script.c script_test.c "$B/lua.o" -o "$B/t" -lm
  echo "== $cc"; "$B/t" "$GOLD" >"$B/log" || { cat "$B/log"; exit 1; }
  if [ "$cc" = "gcc -O2" ]; then cat "$B/log"; else tail -1 "$B/log"; fi
done
if [ -f ../../game/main.lua ]; then   # inside the starter folder: play the sample shift too
  gcc -O2 -std=c99 -I"$SRC" "$SRC/onelua.c" -o "$B/lua_run" -lm 2>/dev/null; "$B/lua_run" shift_test.lua ../../game
fi
echo "SCRIPT CHECKS PASSED"
