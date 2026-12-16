#!/usr/bin/env bash
# Builds the host code generator (rexglue) in WSL with clang 20. Run inside WSL.
set -euo pipefail
# clang 20 as on the old machine (Ubuntu: clang-20; Arch/CachyOS: plain clang is newer, or llvm20 from AUR).
CC_BIN="$(command -v clang-20 || command -v clang)"; CXX_BIN="$(command -v clang++-20 || command -v clang++)"
cd "$HOME/bj3vita"
mkdir -p out
if [ ! -f out/host/build.ninja ]; then
  cmake -S sdk -B out/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="$CC_BIN" -DCMAKE_CXX_COMPILER="$CXX_BIN" \
    -DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2 \
    > out/host_configure.log 2>&1 || { tail -30 out/host_configure.log; exit 1; }
fi
# 7 GB of RAM in WSL: keep the job count moderate.
cmake --build out/host --target rexglue -j 6 > out/host_build.log 2>&1 || { grep -E 'error' out/host_build.log | head -30; exit 1; }
find out/host -maxdepth 3 -type f -name 'rexglue*' -perm -u+x | head
