#!/bin/bash
# O1HEAP_LAYOUT64 check: 64-bit native vs 32-bit (-m32) with the Vita's layout define. Same offsets = PASS.
#   tools/o1heap_layout_test.sh [~/bj3vita]
set -e
ROOT=${1:-$HOME/bj3vita}
HERE=$(cd "$(dirname "$0")" && pwd)
O1=$ROOT/sdk/thirdparty/o1heap/o1heap
CFG="-DO1HEAP_CONFIG_HEADER=\"$ROOT/sdk/include/rex/o1heap_config.h\""
T=$(mktemp -d)
gcc -O1 -I"$O1" "$CFG" "$HERE/o1heap_layout_test.c" -o "$T/t64"
gcc -m32 -O1 -DO1HEAP_LAYOUT64=1 -I"$O1" "$CFG" "$HERE/o1heap_layout_test.c" -o "$T/t32"
gcc -m32 -O1 -I"$O1" "$CFG" "$HERE/o1heap_layout_test.c" -o "$T/t32plain"
"$T/t64" > "$T/a"; "$T/t32" > "$T/b"; "$T/t32plain" > "$T/c"
echo "allocations: $(wc -l < "$T/a")"
if cmp -s "$T/a" "$T/b"; then echo "LAYOUT64 32-bit vs 64-bit: PASS (identical offsets)"; else echo "LAYOUT64: FAIL"; diff "$T/a" "$T/b" | head; fi
if cmp -s "$T/a" "$T/c"; then echo "plain 32-bit vs 64-bit: identical (the define would not be needed)"; else echo "plain 32-bit vs 64-bit: differ (first: $(diff "$T/a" "$T/c" | sed -n 2p)) - the define is needed"; fi
rm -rf "$T"
