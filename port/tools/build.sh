#!/usr/bin/env bash
# Build the VPK and run the packaging gate. Run inside WSL/Linux: bash tools/build.sh
set -euo pipefail
export VITASDK="${VITASDK:-$HOME/vitasdk}"
export PATH="$VITASDK/bin:$PATH"
cd "$(dirname "$0")/.."
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release > build.log 2>&1 || { tail -20 build.log; exit 1; }
cmake --build build >> build.log 2>&1 || { grep -E 'error|Error' build.log | tail -20; exit 1; }
printf 'warnings: %s\n' "$(grep -cE 'warning:' build.log || true)"
python3 tools/check_vpk.py build/bejeweled3.vpk
