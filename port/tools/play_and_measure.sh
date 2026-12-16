#!/usr/bin/env bash
# Plays the Linux reference build through the menus into a board with random moves, sampling guest memory.
#   bash tools/play_and_measure.sh <name> [seconds=240] [prefix="960:START,1560:A,2160:A"] [play_start=2800]
set -uo pipefail
# Off screen (2026-12-15, the user's desktop must stay clear): re-run inside a virtual X display, never WSLg's.
if [ -z "${BJ3_OFFSCREEN:-}" ]; then
  export BJ3_OFFSCREEN=1 SDL_VIDEODRIVER=x11; unset WAYLAND_DISPLAY
  exec xvfb-run -a -s "-screen 0 1280x720x24" bash "$0" "$@"
fi
NAME="${1:?name}"; SECS="${2:-240}"; PREFIX="${3:-960:START,1560:A,2160:A}"; START="${4:-2800}"
ROOT="$HOME/bj3vita"; RUN="$ROOT/out/linux_runs/$NAME"; WIN="$(cd "$(dirname "$0")/.." && pwd)"
rm -rf "$RUN"; mkdir -p "$RUN/userdata"
export REX_USER_DATA_ROOT="$RUN/userdata" REX_BEJEWELED3_SHOTS_EVERY_S=10
export REX_BEJEWELED3_RENDERER=renut REX_RENUT_GPU_BACKEND=vulkan
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
export LD_LIBRARY_PATH="$ROOT/out/linux:$ROOT/sdk/out/linux-amd64"
export REX_BEJEWELED3_INPUT_SCRIPT="$(python3 "$ROOT/tools/random_play_script.py" --prefix "$PREFIX" --start "$START" --end 200000 --seed 1)"
cd "$ROOT/out/linux"; rm -rf logs shots
./bejeweled3 --log_max_file_size_mb=400 --log_max_files=2 > "$RUN/stdout.log" 2>&1 &
pid=$!
sed 's/\r$//' "$WIN/tools/measure_guest_mem.py" > /tmp/measure_guest_mem.py
python3 /tmp/measure_guest_mem.py $pid 5 "$RUN/mem.csv" > "$RUN/mem_peak.txt" &
mpid=$!
sleep "$SECS"; kill -INT $pid 2>/dev/null; sleep 5; kill -9 $pid 2>/dev/null; wait $mpid
cat "$RUN/mem_peak.txt"
echo "violations: $(cat logs/*.log 2>/dev/null | grep -c 'Unhandled guest access')"
grep -hoE 'fps[^|]{0,40}' logs/*.log | tail -3
shots=$(find "$ROOT/out/linux" -name '*.rgba' | head -1 | xargs -r dirname)
[ -n "$shots" ] && python3 "$ROOT/tools/shots_to_png.py" "$shots" --sheet "$RUN/sheet.jpg" --scale 0.25 >/dev/null 2>&1 && mv "$shots"/*.png "$RUN/"; rm -f "$shots"/*.rgba
mkdir -p "$WIN/runs/$NAME"; cp "$RUN/sheet.jpg" "$RUN/mem.csv" "$RUN/mem_peak.txt" "$WIN/runs/$NAME/" 2>/dev/null
echo "copied to port/runs/$NAME"
