#!/bin/sh
# Headless SDL3 GPU test on lavapipe. Linux. Needs cmake, ninja, git, glslc, spirv-val, and on Ubuntu:
#   apt install mesa-vulkan-drivers vulkan-validationlayers glslc spirv-tools
# Optional: SDL_SRC=<checkout of SDL release-3.4.22> skips the clone.
set -e
cd "$(dirname "$0")"; B=${BUILD_DIR:-$PWD/build}; mkdir -p "$B"
SRC=${SDL_SRC:-$B/SDL}
[ -d "$SRC" ] || git clone -q --depth 1 -b release-3.4.22 https://github.com/libsdl-org/SDL "$SRC"
if [ ! -f "$B/inst/lib/pkgconfig/sdl3.pc" ]; then
  cmake -S "$SRC" -B "$B/sdl" -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_UNIX_CONSOLE_BUILD=ON -DSDL_X11=OFF -DSDL_WAYLAND=OFF \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DCMAKE_INSTALL_LIBDIR=lib -DCMAKE_INSTALL_PREFIX="$B/inst" >"$B/sdl.log"
  ninja -C "$B/sdl" install >>"$B/sdl.log"
fi
glslc -x hlsl -fshader-stage=vert -fentry-point=vs_main quad.hlsl -o "$B/quad.vert.spv"
glslc -x hlsl -fshader-stage=frag -fentry-point=fs_main quad.hlsl -o "$B/quad.frag.spv"
spirv-val "$B/quad.vert.spv"; spirv-val "$B/quad.frag.spv"
F="$(PKG_CONFIG_PATH="$B/inst/lib/pkgconfig" pkg-config --cflags --static --libs sdl3) -lm"
gcc -std=c17 -O2 -Wall -Wextra gpu_smoke.c -o "$B/smoke" $F
gcc -std=c17 -O2 -DPLANT_BUG gpu_smoke.c -o "$B/planted" $F
export VK_DRIVER_FILES=${VK_DRIVER_FILES:-/usr/share/vulkan/icd.d/lvp_icd.json}
export VK_INSTANCE_LAYERS=VK_LAYER_KHRONOS_validation VK_KHRONOS_VALIDATION_VALIDATE_SYNC=1 VK_VALIDATION_VALIDATE_SYNC=1
cd "$B"; BAD='VUID|SYNC-HAZARD|Validation Error'
./smoke >smoke.log 2>&1 || { cat smoke.log; exit 1; }
if grep -E "$BAD" smoke.log; then echo "FAIL: validation messages"; exit 1; fi
cat smoke.log
./planted >planted.log 2>&1 || true
if grep -qE "$BAD" planted.log; then echo "ok planted binding bug was reported by validation"; else echo "FAIL: validation is not running"; exit 1; fi
echo "GPU SMOKE PASSED"
