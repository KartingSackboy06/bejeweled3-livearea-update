#!/usr/bin/env bash
# Builds the code generator (rexglue) for this PC.
set -euo pipefail
# clang 20 where it has its own name, otherwise the system's clang.
CC_BIN="$(command -v clang-20 || command -v clang)"; CXX_BIN="$(command -v clang++-20 || command -v clang++)"
cd "${BJ3_WORK:-$HOME/bj3vita}"
mkdir -p out
if [ ! -f out/host/build.ninja ]; then
  cmake -S sdk -B out/host -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_C_COMPILER="$CC_BIN" -DCMAKE_CXX_COMPILER="$CXX_BIN" \
    -DCMAKE_C_FLAGS=-march=x86-64-v2 -DCMAKE_CXX_FLAGS=-march=x86-64-v2 \
    > out/host_configure.log 2>&1 || { tail -30 out/host_configure.log; exit 1; }
fi
# (a moderate number of jobs: some of these files need a lot of memory)
cmake --build out/host --target rexglue -j 6 > out/host_build.log 2>&1 || { grep -E 'error' out/host_build.log | head -30; exit 1; }
find out/host -maxdepth 3 -type f -name 'rexglue*' -perm -u+x | head
