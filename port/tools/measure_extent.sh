#!/usr/bin/env bash
# Guest memory extent per region (tools/guest_extent.py) over one run: menus, then random moves on a board.
#   bash tools/measure_extent.sh <name> [seconds=200]
# Output: ~/bj3vita/out/linux_runs/<name>/extent.txt, copied to port/runs/<name>/.
set -uo pipefail
# Off screen (2026-12-15, the user's desktop must stay clear): re-run inside a virtual X display, never WSLg's.
if [ -z "${BJ3_OFFSCREEN:-}" ]; then
  export BJ3_OFFSCREEN=1 SDL_VIDEODRIVER=x11; unset WAYLAND_DISPLAY
  exec xvfb-run -a -s "-screen 0 1280x720x24" bash "$0" "$@"
fi
NAME="${1:?name}"; SECS="${2:-200}"
ROOT="$HOME/bj3vita"; RUN="$ROOT/out/linux_runs/$NAME"; WIN="$(cd "$(dirname "$0")/.." && pwd)"
rm -rf "$RUN"; mkdir -p "$RUN/userdata"
export REX_USER_DATA_ROOT="$RUN/userdata" REX_BEJEWELED3_RENDERER=renut REX_RENUT_GPU_BACKEND=vulkan
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json LD_LIBRARY_PATH="$ROOT/out/linux:$ROOT/sdk/out/linux-amd64"
export REX_BEJEWELED3_INPUT_SCRIPT="$(python3 "$ROOT/tools/random_play_script.py" --prefix 960:START,1560:A,2160:A \
  --start 2800 --end 200000 --seed 1)"
sed 's/\r$//' "$WIN/tools/guest_extent.py" > /tmp/guest_extent.py
cd "$ROOT/out/linux"; rm -rf logs
nice ./bejeweled3 --log_max_file_size_mb=400 --log_max_files=2 > "$RUN/stdout.log" 2>&1 &
pid=$!
base=""
for _ in $(seq 1 60); do
  base=$(grep -hoiE 'virtual[^0-9]*(0x)?[0-9a-f]{9,}' logs/*.log 2>/dev/null | grep -oiE '(0x)?[0-9a-f]{9,}$' | head -1)
  [ -n "$base" ] && break; sleep 1
done
case "$base" in 0x*|0X*) ;; "") base=0x100000000 ;; *) base="0x$base" ;; esac
echo "virtual_membase $base"
nice python3 /tmp/guest_extent.py $pid 10 "$RUN/extent.txt" "$base" &
epid=$!
sleep "$SECS"; kill -INT $pid 2>/dev/null; sleep 8; kill -9 $pid 2>/dev/null
wait $epid
cp logs/*.log "$RUN/" 2>/dev/null
mkdir -p "$WIN/runs/$NAME"; cp "$RUN/extent.txt" "$WIN/runs/$NAME/"
