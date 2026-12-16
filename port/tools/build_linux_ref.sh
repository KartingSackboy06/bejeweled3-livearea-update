#!/usr/bin/env bash
# Linux PC reference build of the game (Renut renderer on Vulkan), used to develop and measure the 32-bit guest memory
# model before moving to the Vita. Run inside WSL. Logs: ~/bj3vita/out/linux_configure.log, linux_build.log
set -euo pipefail
# clang 20 as on the old machine (Ubuntu: clang-20; Arch/CachyOS: plain clang is newer, or llvm20 from AUR).
CC_BIN="$(command -v clang-20 || command -v clang)"; CXX_BIN="$(command -v clang++-20 || command -v clang++)"
cd "$HOME/bj3vita"
JOBS="${JOBS:-4}"
if [ ! -d out/renut_shader_dump ]; then
  python3 tools/renut_shader_dump.py --image out/default_image.bin --out out/renut_shader_dump > out/shader_dump.log 2>&1 \
    || { tail -20 out/shader_dump.log; exit 1; }
  tail -2 out/shader_dump.log
fi
if [ ! -f out/linux/build.ninja ]; then
  cmake -S app -B out/linux -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DCMAKE_C_COMPILER="$CC_BIN" -DCMAKE_CXX_COMPILER="$CXX_BIN" \
    -DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2 \
    -DBEJEWELED3_RENUT_RENDERER=ON -DBEJEWELED3_PERF_POST=ON \
    > out/linux_configure.log 2>&1 || { tail -30 out/linux_configure.log; exit 1; }
fi
start=$(date +%s)
cmake --build out/linux -j "$JOBS" > out/linux_build.log 2>&1 || { grep -E 'error:|Error ' out/linux_build.log | head -30; exit 1; }
echo "build: $(( $(date +%s) - start )) s"
find out/linux -maxdepth 2 -type f -name 'bejeweled3*' -perm -u+x
