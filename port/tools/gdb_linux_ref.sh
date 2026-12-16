#!/usr/bin/env bash
# Runs the Linux reference build under gdb and prints the stack at the first SIGSEGV (a guest access violation).
#   bash tools/gdb_linux_ref.sh [seconds=40]
set -uo pipefail
# Off screen (2026-12-15, the user's desktop must stay clear): re-run inside a virtual X display, never WSLg's.
if [ -z "${BJ3_OFFSCREEN:-}" ]; then
  export BJ3_OFFSCREEN=1 SDL_VIDEODRIVER=x11; unset WAYLAND_DISPLAY
  exec xvfb-run -a -s "-screen 0 1280x720x24" bash "$0" "$@"
fi
ROOT="$HOME/bj3vita"; RUN="$ROOT/out/linux_runs/gdb"
rm -rf "$RUN"; mkdir -p "$RUN/userdata"
command -v gdb >/dev/null || { echo "gdb missing: sudo apt install gdb"; exit 1; }
export REX_USER_DATA_ROOT="$RUN/userdata" REX_BEJEWELED3_RENDERER=renut REX_RENUT_GPU_BACKEND=vulkan
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json
export LD_LIBRARY_PATH="$ROOT/out/linux:$ROOT/sdk/out/linux-amd64"
cd "$ROOT/out/linux"
rm -rf logs
cat > "$RUN/cmds.gdb" <<'EOF'
set pagination off
set print thread-events off
handle SIGSEGV stop print
handle SIGBUS stop print
handle SIGUSR1 nostop noprint pass
handle SIGUSR2 nostop noprint pass
handle SIGPIPE nostop noprint pass
run --log_max_file_size_mb=500 --log_max_files=2
echo \n=== BACKTRACE ===\n
bt 25
echo \n=== REGISTERS ===\n
info registers rip rdi rsi rdx rcx
x/6i $pc-12
kill
quit
EOF
timeout "${1:-40}" gdb -q -batch -x "$RUN/cmds.gdb" ./bejeweled3 > "$RUN/gdb.log" 2>&1
grep -nE 'SIGSEGV|SIGBUS|=== ' "$RUN/gdb.log" | head
sed -n '/=== BACKTRACE ===/,$p' "$RUN/gdb.log" | cut -c1-220 | head -50
