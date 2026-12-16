#!/usr/bin/env bash
# Records an MP4 of the Linux reference build playing (menus, then random moves on a Classic board).
#   bash tools/record_video.sh <name> [from_frame=600] [frames=3000] [seconds=170]
# Output: port/runs/<name>/<name>.mp4 (30 fps game frames, half resolution). The raw frames are deleted after encoding.
set -uo pipefail
# Off screen (2026-12-15, the user's desktop must stay clear): re-run inside a virtual X display, never WSLg's.
if [ -z "${BJ3_OFFSCREEN:-}" ]; then
  export BJ3_OFFSCREEN=1 SDL_VIDEODRIVER=x11; unset WAYLAND_DISPLAY
  exec xvfb-run -a -s "-screen 0 1280x720x24" bash "$0" "$@"
fi
NAME="${1:?name}"; FROM="${2:-600}"; FRAMES="${3:-3000}"; SECS="${4:-170}"
ROOT="$HOME/bj3vita"; RUN="$ROOT/out/linux_runs/$NAME"; WIN="$(cd "$(dirname "$0")/.." && pwd)"
rm -rf "$RUN"; mkdir -p "$RUN/userdata"
export REX_USER_DATA_ROOT="$RUN/userdata"
export REX_BEJEWELED3_RENDERER=renut REX_RENUT_GPU_BACKEND=vulkan
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
export LD_LIBRARY_PATH="$ROOT/out/linux:$ROOT/sdk/out/linux-amd64"
export REX_BEJEWELED3_INPUT_SCRIPT="$(python3 "$ROOT/tools/random_play_script.py" --prefix "960:START,1560:A,2160:A" \
  --start 2800 --end 200000 --seed 1)"
cd "$ROOT/out/linux"; rm -rf logs captures
timeout --signal=INT --kill-after=10 "$SECS" ./bejeweled3 --log_max_file_size_mb=400 --log_max_files=2 \
  --bejeweled3_test_seed=12345 --bejeweled3_video_from_frame="$FROM" --bejeweled3_video_frames="$FRAMES" \
  > "$RUN/stdout.log" 2>&1
echo "game exit $?"
raw=$(ls captures/*.rgba 2>/dev/null | head -1)
[ -z "$raw" ] && { echo "no recording written"; exit 1; }
cat "${raw%.rgba}.txt"; echo
FFMPEG=ffmpeg bash "$ROOT/tools/make_video.sh" "$raw" 16 180
mkdir -p "$WIN/runs/$NAME"
cp "${raw%.rgba}.mp4" "$WIN/runs/$NAME/$NAME.mp4"; cp "${raw%.rgba}.sheet.png" "$WIN/runs/$NAME/sheet.png" 2>/dev/null
rm -f "$raw"
ls -la "$WIN/runs/$NAME"
