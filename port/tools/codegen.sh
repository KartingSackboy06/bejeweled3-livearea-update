#!/usr/bin/env bash
# Linux equivalent of bejeweled3-nx's tools/codegen.ps1 -PostPasses: translates default.xex to C++ in app/generated,
# then runs the post-codegen passes. Run inside WSL after tools/build_codegen.sh.
set -euo pipefail
ROOT="$HOME/bj3vita"
REX="$(find "$ROOT/sdk/out" "$ROOT/out/host" -type f -name rexglue -perm -u+x 2>/dev/null | head -1)"
[ -x "$REX" ] || { echo "rexglue not found; run tools/build_codegen.sh"; exit 1; }
[ -f "$ROOT/assets/game_root/default.xex" ] || { echo "default.xex missing; run tools/setup_workspace.sh"; exit 1; }
mkdir -p "$ROOT/out"
echo "== codegen with $REX"
cd "$ROOT/app"
export REX_MAX_JUMP_TABLE_ENTRIES=4096
export REXGLUE_DUMP_IMAGE="$ROOT/out/default_image.bin"
start=$(date +%s)
"$REX" codegen bejeweled3_manifest.toml > "$ROOT/out/codegen.log" 2>&1 || { tail -30 "$ROOT/out/codegen.log"; exit 1; }
echo "codegen: $(( $(date +%s) - start )) s"
tail -5 "$ROOT/out/codegen.log"
if [ "${1:-}" != "--no-post" ]; then
  python3 "$ROOT/tools/post_codegen.py" > "$ROOT/out/post_codegen.log" 2>&1 || { tail -30 "$ROOT/out/post_codegen.log"; exit 1; }
  tail -3 "$ROOT/out/post_codegen.log"
  printf 'optimised+perf' > "$ROOT/app/generated/codegen_profile.txt"
fi
echo "generated: $(find "$ROOT/app/generated" -type f | wc -l) files, $(du -sh "$ROOT/app/generated" | cut -f1)"
