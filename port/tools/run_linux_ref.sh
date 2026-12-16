#!/usr/bin/env bash
# One test run of the Linux reference build (Linux version of bejeweled3-nx's tools/win/bj3_run.ps1).
#   bash tools/run_linux_ref.sh <name> [seconds=60] [shots_every=3] [KEY=value ...]
# User data, log and screenshots: ~/bj3vita/out/linux_runs/<name>/
# BJ3_BUILD=out/linux_win picks another build directory (default out/linux).
set -uo pipefail
# Off screen (2026-12-15, the user's desktop must stay clear): re-run inside a virtual X display, never WSLg's.
# BJ3_HEADLESS=gamescope: gamescope's headless backend instead (the real GPU through RADV; Xvfb has no DRI3, so only
# lavapipe can present there, and it is not installed on CachyOS).
if [ -z "${BJ3_OFFSCREEN:-}" ]; then
  export BJ3_OFFSCREEN=1
  if [ "${BJ3_HEADLESS:-}" = gamescope ]; then
    # BJ3_SHOW=1: a visible gamescope window on the desktop (the user asked to watch the tests, 2026-12-15).
    if [ -n "${BJ3_SHOW:-}" ]; then exec gamescope -W ${BJ3_W:-1280} -H ${BJ3_H:-720} -w ${BJ3_W:-1280} -h ${BJ3_H:-720} -- bash "$0" "$@"; fi
    exec gamescope --backend headless -W ${BJ3_W:-1280} -H ${BJ3_H:-720} -w ${BJ3_W:-1280} -h ${BJ3_H:-720} -- bash "$0" "$@"
  fi
  export SDL_VIDEODRIVER=x11; unset WAYLAND_DISPLAY
  exec xvfb-run -a -s "-screen 0 1280x720x24" bash "$0" "$@"
fi
NAME="${1:?run name}"; SECS="${2:-60}"; EVERY="${3:-3}"; shift $(( $# < 3 ? $# : 3 ))
ROOT="$HOME/bj3vita"; BUILD="$ROOT/${BJ3_BUILD:-out/linux}"; RUN="$ROOT/out/linux_runs/$NAME"
rm -rf "$RUN"; mkdir -p "$RUN/userdata"
export REX_USER_DATA_ROOT="$RUN/userdata"
export REX_BEJEWELED3_SHOTS_EVERY_S="$EVERY"
export REX_BEJEWELED3_RENDERER=renut REX_RENUT_GPU_BACKEND=vulkan
[ "${BJ3_HEADLESS:-}" = gamescope ] || export VK_ICD_FILENAMES="${VK_ICD_FILENAMES:-/usr/share/vulkan/icd.d/lvp_icd.json}"   # Mesa lavapipe (software)
# No dummy audio: this SDL lacks the dummy driver, and without audio the game reads a null object at startup.
# WSLg's PulseAudio is used instead.
export LD_LIBRARY_PATH="$BUILD:$ROOT/sdk/out/linux-amd64${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
for kv in "$@"; do export "$kv"; done
cd "$BUILD"
rm -f "$BUILD/shots/"*.rgba 2>/dev/null
start=$(date +%s)
rm -rf "$BUILD/logs"
# One big log file: a fault loop otherwise rotates the startup lines away. RUN_ARGS adds cvars (--name=value).
timeout --signal=INT --kill-after=10 "$SECS" ./bejeweled3 --log_max_file_size_mb=400 --log_max_files=2 ${RUN_ARGS:-} \
  > "$RUN/stdout.log" 2>&1
code=$?
# The game hard-exits without unlinking its 4.5 GB guest-memory file in /dev/shm; once a few runs had piled up there,
# the next one died with SIGBUS in NtAllocateVirtualMemory (2026-12-15). Removed when no game is left running.
pgrep -x bejeweled3 >/dev/null || rm -f /dev/shm/xenia_memory_*
echo "exit $code after $(( $(date +%s) - start )) s"
find "$RUN/userdata" "$BUILD" -maxdepth 3 -newer "$RUN/stdout.log" -name '*.log' 2>/dev/null | head -3
tail -15 "$RUN/stdout.log"
shots=$(find "$BUILD" "$RUN" -path '*/shots/*.rgba' 2>/dev/null | head -1 | xargs -r dirname)
if [ -n "$shots" ]; then
  python3 "$ROOT/tools/shots_to_png.py" "$shots" --sheet "$RUN/sheet.jpg" --scale 0.25 > /dev/null 2>&1 && \
    mv "$shots"/*.png "$RUN/" 2>/dev/null; rm -f "$shots"/*.rgba
  echo "shots: $(ls "$RUN"/*.png 2>/dev/null | wc -l), sheet: $RUN/sheet.jpg"
else
  echo "no shots written"
fi
