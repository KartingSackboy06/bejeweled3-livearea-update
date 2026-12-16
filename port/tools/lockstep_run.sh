#!/usr/bin/env bash
# Lockstep gate, recording side (OPTIMIZATION_RULES.md 4.1): one run of the Linux reference build with a fixed RNG
# seed and a fixed random-play input script, writing every MTRand draw to <run>/rng.bin.
# Needs a build configured with -DBEJEWELED3_RNG_TRACE=ON.
#   bash tools/lockstep_run.sh <name> [seconds=100] [test_seed=12345] [script_seed=1]
# Compare two runs with tools/rng_compare.py <runA>/rng.bin <runB>/rng.bin
set -uo pipefail
NAME="${1:?name}"; SECS="${2:-100}"; SEED="${3:-12345}"; SSEED="${4:-1}"
ROOT="$HOME/bj3vita"; RUN="$ROOT/out/linux_runs/$NAME"; WIN="$(cd "$(dirname "$0")/.." && pwd)"
rm -rf "$RUN"; mkdir -p "$RUN/userdata"
export REX_USER_DATA_ROOT="$RUN/userdata" REX_BEJEWELED3_SHOTS_EVERY_S=15
export REX_BEJEWELED3_RENDERER=renut REX_RENUT_GPU_BACKEND=vulkan
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
# BUILD=<dir under out/> picks the binary (default linux, the reference); each build dir holds its own runtime .so.
BUILD="${BUILD:-linux}"
export LD_LIBRARY_PATH="$ROOT/out/$BUILD:$ROOT/sdk/out/linux-amd64"
# Menus: START every 40 frames from 300 to 900, then A every 40 frames from 980 to 1500 (the title, Play, Classic,
# How to Play dismissed): the board at ~frame 1114, ~30 s in (the old 960/1560/2160 presses took ~80 s; 2026-12-15).
# The moves are anchored to the 205th MTRand seed, the board's with this prefix (seeding order is identical from run
# to run, its frame is not, since loading is paced by the wall clock).
ANCHOR="${ANCHOR:-205}"
PREFIX=""; for f in $(seq 300 40 900); do PREFIX="$PREFIX$f:START,"; done
for f in $(seq 980 40 1500); do PREFIX="$PREFIX$f:A,"; done
export REX_BEJEWELED3_INPUT_SCRIPT="$(python3 "$ROOT/tools/random_play_script.py" --prefix "${PREFIX%,}" \
  --start 1600 --end 200000 --seed "$SSEED" --anchored)"
GATE_ARGS="--bejeweled3_input_anchor_seed=$ANCHOR ${GATE_ARGS:-}"
cd "$ROOT/out/$BUILD"; rm -rf logs shots
# --bejeweled3_fps=30: every presented frame runs exactly two 1/60 s logic updates (the Xbox 360's own rhythm). At 60
# the port gives each frame 1 or 2 updates by wall-clock time, so input keyed to frames lands on different logic
# updates from run to run and the gate would compare timing, not logic.
# Off screen (2026-12-15, the user's desktop must stay clear): a virtual X display, never WSLg's.
unset WAYLAND_DISPLAY; export SDL_VIDEODRIVER=x11
xvfb-run -a -s "-screen 0 1280x720x24" \
timeout --signal=INT --kill-after=10 "$SECS" ./bejeweled3 --log_max_file_size_mb=400 --log_max_files=2 \
  --bejeweled3_fps=30 --bejeweled3_test_seed="$SEED" --bejeweled3_rng_trace="$RUN/rng.bin" ${GATE_ARGS:-} \
  > "$RUN/stdout.log" 2>&1
echo "exit $? ; violations: $(cat logs/*.log 2>/dev/null | grep -c 'Unhandled guest access')"
grep -h '\[test\]' logs/*.log 2>/dev/null | head -3
cp logs/*.log "$RUN/" 2>/dev/null
shots=$(find "$ROOT/out/linux" -name '*.rgba' | head -1 | xargs -r dirname)
[ -n "$shots" ] && python3 "$ROOT/tools/shots_to_png.py" "$shots" --sheet "$RUN/sheet.jpg" --scale 0.25 >/dev/null 2>&1 \
  && mv "$shots"/*.png "$RUN/"; rm -f "$shots"/*.rgba 2>/dev/null
mkdir -p "$WIN/runs/$NAME"; cp "$RUN/sheet.jpg" "$WIN/runs/$NAME/" 2>/dev/null
ls -la "$RUN/rng.bin"
