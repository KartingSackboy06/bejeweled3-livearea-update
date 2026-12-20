#!/usr/bin/env bash
# Bejeweled 3 for PS Vita: everything in one step, from your own copy of the game to the VPK and the data folder.
#
#   ./build.sh "/path/to/your Bejeweled 3 XBLA package"
#
#   ./build.sh --data-only "/path/to/the package"     only the data folder, for a VPK you downloaded (no VitaSDK needed)
#
# The result is in release/:
#   bejeweled3.vpk   install this on the Vita with VitaShell
#   bejeweled3/      copy this folder to ux0:data/ (made from your copy of the game: never share it)
#
# Needs Linux with git, cmake, ninja, python3 (numpy, Pillow, xxhash, zstandard), clang, zstd, curl, ffmpeg and rsvg-convert.
# VitaSDK is installed to ~/vitasdk if $VITASDK points nowhere. A step that is done is not repeated: after an error, fix the
# cause and start the script again. BJ3_WORK: the work folder (default: work/ beside this script); JOBS: compile jobs.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
PORT="$HERE"; [ -d "$HERE/port" ] && PORT="$HERE/port"
export BJ3_WORK="${BJ3_WORK:-$HERE/work}"
W="$BJ3_WORK"; OUT="$HERE/release"; LOG="$W.logs"; JOBS="${JOBS:-$(nproc)}"
UPSTREAM="${BJ3_UPSTREAM:-https://github.com/ChanseyIsTheBest/bejeweled3-nx.git}"; BASE=6d6f3d7
DATA_ONLY=0; [ "${1:-}" = --data-only ] && { DATA_ONLY=1; shift; }
PKG="${1:-}"
say() { printf '\n== %s\n' "$*"; }
die() { printf '\nSTOP: %s\n' "$*" >&2; exit 1; }
again() { local i; for i in 1 2 3; do "$@" && return 0; echo "-- attempt $i failed: $*"; sleep $((i * 10)); done; return 1; }  # for downloads
mkdir -p "$LOG" "$OUT/bejeweled3/game_root"
step() {  # step <name> <what> <command...>: once, with its output in a log file
  local name=$1 what=$2; shift 2
  [ -e "$LOG/$name.done" ] && { echo "   $what: done before"; return 0; }
  say "$what"
  { set -e; "$@"; } > "$LOG/$name.log" 2>&1 &  # in the background: only there the first error ends the step
  wait $! || { tail -25 "$LOG/$name.log" >&2; die "$what failed. The whole output: $LOG/$name.log"; }
  touch "$LOG/$name.done"
}

# --- tools ---------------------------------------------------------------------------------------------------------------
missing=""
for t in git cmake ninja python3 clang zstd curl ffmpeg rsvg-convert; do command -v "$t" > /dev/null || missing="$missing $t"; done
for m in numpy PIL xxhash zstandard; do python3 -c "import $m" 2> /dev/null || missing="$missing python3-$m"; done
[ -z "$missing" ] || die "please install:$missing"
[ -e "$LOG/game.done" ] || [ -f "$PKG" ] || die "give the path of your Bejeweled 3 XBLA package: ./build.sh \"/path/to/the package\""
[ -z "$PKG" ] || PKG="$(realpath "$PKG")"
if [ $DATA_ONLY = 0 ]; then
export VITASDK="${VITASDK:-$HOME/vitasdk}" PATH="${VITASDK:-$HOME/vitasdk}/bin:$PATH"
get_vitasdk() { rm -rf "$W.vdpm"; again git clone -q https://github.com/vitasdk/vdpm "$W.vdpm" && cd "$W.vdpm" && ./bootstrap-vitasdk.sh && ./install-all.sh; }
command -v arm-vita-eabi-gcc > /dev/null || step vitasdk "VitaSDK (downloads about 1 GB)" get_vitasdk
for l in libkubridge_stub.a libSDL3.a libSceShaccCg_stub.a libopus.a; do
  [ -f "$VITASDK/arm-vita-eabi/lib/$l" ] || die "$l is missing in VitaSDK: run install-all.sh of https://github.com/vitasdk/vdpm"
done
fi

# --- sources -------------------------------------------------------------------------------------------------------------
get_sources() {
  # (no tags: the SDK's version check would take the game's for its own)
  rm -rf "$W" && again git clone -q --no-tags "$UPSTREAM" "$W" && cd "$W" && git config core.autocrlf false && git checkout -q -b vita "$BASE"
  git apply --whitespace=nowarn "$PORT/bj3vita.patch"
  git add -A  # (the state of the sources the step "the port's changes" goes back to)
  mkdir -p tools/vita && cp -r "$PORT/vita/sce_sys" tools/vita/  # LiveArea pictures
}
get_thirdparty() { cd "$W" && again python3 tools/fetch_thirdparty.py && again bash "$PORT/tools/fetch_block_codecs.sh" && again bash "$PORT/tools/fetch_dxc.sh"; }
get_game() { cd "$W" && python3 tools/stfs_extract.py "$PKG" assets/game_root && [ -f assets/game_root/default.xex ] && [ -f assets/game_root/main.rsb ]; }
# (from nothing each time: its last passes must not see their own output)
translate() {
  rm -rf "$W/app/generated"; mkdir -p "$W/app/generated/default"
  # which function goes into which file: the profile of real play and the port's changes go by these files
  zstd -dqc "$PORT/codegen.partition.json.zst" > "$W/app/generated/default/codegen.partition.json"
  bash "$PORT/tools/build_codegen.sh" && bash "$PORT/tools/codegen.sh"
}
shader_dump() { cd "$W" && python3 tools/renut_shader_dump.py --image out/default_image.bin --out out/renut_shader_dump; }
# The changes to the translated code. Some of these scripts changed the sources too when they were made; the sources have all that
# already (bj3vita.patch), so whatever they do there is taken back.
patches() {
  cd "$PORT"
  local p
  touch "$LOG/patches.list"  # the ones done: none is applied twice if this step is interrupted
  for p in $(cat patches/ORDER); do
    grep -qx "$p" "$LOG/patches.list" && continue
    case $p in apply_vita_bg_prefetch|apply_vita_release) git -C "$W" checkout -- . ;; esac  # (these two go by the finished sources)
    echo "-- $p"; python3 "patches/$p.py" "$W" || return 1
    echo "$p" >> "$LOG/patches.list"
  done
  # the profile of real play (which code runs often): a clearly faster program
  if [ -f "$PORT/pgo_vita.tar.zst" ]; then
    rm -rf "$W/pgo_vita"
    zstd -dc "$PORT/pgo_vita.tar.zst" | tar -x -C "$W"
    local f; for f in "$W"/pgo_vita/*@W@*; do mv "$f" "${f/@W@/${W//\//#}#}"; done  # these names hold the work folder's path
  fi
}
step sources "the sources" get_sources
step thirdparty "third-party sources" get_thirdparty
step game "your copy of the game" get_game
step translate "translating the game's program to C++" translate
step shaders "the game's shaders" shader_dump
step patches "the port's changes" patches

# --- the program ---------------------------------------------------------------------------------------------------------
configure() {
  local pgo=""; [ -d "$W/pgo_vita" ] && pgo=use
  mkdir -p "$W/out/vita"; [ -f "$PORT/hot_order.ld" ] && cp "$PORT/hot_order.ld" "$W/out/vita/"
  local tc="$W/tools/vita/cmake/vita-arm.cmake"  # no path of this PC in the program:
  grep -q file-prefix-map "$tc" || sed -i "s|set(_VITA_ARCH_FLAGS \"|&-ffile-prefix-map=$W=. |" "$tc"
  cmake -G Ninja -S "$W/app" -B "$W/out/vita" -DCMAKE_TOOLCHAIN_FILE="$W/tools/vita/cmake/vita-arm.cmake" -DCMAKE_BUILD_TYPE=Release \
    -DBEJEWELED3_GUEST_WINDOW=ON -DBEJEWELED3_RNG_TRACE=OFF -DBEJEWELED3_NATIVE_RENDERER=OFF -DREXGLUE_BUILD_TESTS=OFF -DBEJEWELED3_PGO="$pgo"
}
if [ $DATA_ONLY = 0 ]; then
step configure "configuring" configure
say "compiling with $JOBS jobs (the first time: an hour or more)"
nice -n 10 ninja -C "$W/out/vita" -j "$JOBS" > "$LOG/compile.log" 2>&1 || { grep -m5 -A6 "error" "$LOG/compile.log" >&2; die "compiling failed: $LOG/compile.log"; }
cp "$W/out/vita/bejeweled3.vpk" "$OUT/bejeweled3.vpk"
fi

# --- the game's data for the Vita ----------------------------------------------------------------------------------------
G="$W/assets/game_root"; D="$OUT/bejeweled3"
textures() { python3 "$PORT/tools/rsb_vita_repack.py" "$G/main.rsb" "$W/out/main_1.rsb" --view 0.75 --limit 60 --keep-tex FONTS --jobs "$JOBS"; }
controls() { python3 "$PORT/tools/rsb_vita_controls.py" "$W/out/main_1.rsb" "$W/out/main_2.rsb" && python3 "$PORT/tools/rsb_vita_strings.py" "$W/out/main_2.rsb"; }
sounds() { python3 "$PORT/tools/rsb_vita_sounds.py" "$W/out/main_2.rsb" "$D/game_root/main.rsb" "$D/game_root/sounds.bin" --jobs "$JOBS"; }
movie() { python3 "$PORT/tools/intro_vita.py" "$(find "$G" -iname intro.wmv | head -1)" "$D/game_root/intro_vita.mp4"; }
shader_pack() {
  cd "$W"; local x; x="$(find out -type f -name XenosRecomp -perm -u+x | head -1)"
  if [ -z "$x" ]; then
    cmake -G Ninja -S app/thirdparty/reblue-XenosRecomp -B out/xenos_recomp -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
    cmake --build out/xenos_recomp -j "$JOBS"; x="$(find out/xenos_recomp -type f -name XenosRecomp -perm -u+x | head -1)"
  fi
  rm -rf out/vita_shaders; mkdir -p out/vita_shaders/hlsl
  "$x" out/renut_shader_dump out/vita_shaders/hlsl_cache.cpp app/thirdparty/reblue-XenosRecomp/XenosRecomp/shader_common.h out/vita_shaders/hlsl
  cd out/vita_shaders && python3 "$PORT/tools/vita_cg.py" hlsl_cache.cpp hlsl vita_shaders.pack --cg-dir cg && cp vita_shaders.pack "$D/"
}
rest() { cd "$G" && find . -type f ! -name main.rsb ! -iname intro.wmv -exec cp --parents {} "$D/game_root/" \;; }
step textures "textures for the Vita" textures
step controls "Vita buttons and texts" controls
step sounds "sounds and music" sounds
step movie "the intro movie" movie
step pack "the shader pack" shader_pack
step rest "the game's other files" rest
rm -f "$W/out/main_1.rsb" "$W/out/main_2.rsb"
say "finished"
[ $DATA_ONLY = 1 ] || echo "   $OUT/bejeweled3.vpk: install it with VitaShell"
echo "   $OUT/bejeweled3/: copy this folder to ux0:data/ ($(du -sh "$OUT/bejeweled3" | cut -f1)). It is made from your game: do not share it."
