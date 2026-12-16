#!/usr/bin/env bash
# Lists thirdparty folders the SDK's CMake files reference that are not on disk.
cd "$HOME/bj3vita/sdk"
grep -rhoE 'thirdparty/[A-Za-z0-9_.+-]+' --include=CMakeLists.txt --include='*.cmake' . | sort -u |
while read -r d; do [ -e "$d" ] || echo "MISSING $d"; done
echo done
