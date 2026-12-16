#!/usr/bin/env bash
# Sets up the work tree: bejeweled3-nx at the commit this port is based on, the port's changes on branch `vita`,
# the third-party sources, and the game extracted from your own XBLA package.
#   BJ3_PKG=/path/to/your/XBLA/package bash port/tools/setup_workspace.sh
# BJ3_WORK (default ~/bj3vita) is where the tree goes.
set -euo pipefail
PORT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="${BJ3_WORK:-$HOME/bj3vita}"
UPSTREAM="${BJ3_UPSTREAM:-https://github.com/ChanseyIsTheBest/bejeweled3-nx.git}"
BASE=6d6f3d7
: "${BJ3_PKG:?set BJ3_PKG to your Bejeweled 3 XBLA package file (the STFS/LIVE container)}"

if [ ! -d "$WORK/.git" ]; then
  git clone -q "$UPSTREAM" "$WORK"
  git -C "$WORK" checkout -q -b vita "$BASE"
  git -C "$WORK" tag -d v1.0.2 >/dev/null 2>&1 || true   # the tag confuses sdk/cmake/rex_version.cmake
  git -C "$WORK" apply --whitespace=nowarn "$PORT/bj3vita_vita.patch"
fi
cd "$WORK"
git config core.autocrlf false
echo "work tree: $WORK ($(git rev-parse --abbrev-ref HEAD) @ $(git rev-parse --short HEAD))"

python3 tools/fetch_thirdparty.py 2>&1 | tail -4
bash "$PORT/tools/fetch_block_codecs.sh" 2>&1 | tail -2
bash "$PORT/tools/fetch_dxc.sh" 2>&1 | tail -2

if [ ! -f assets/game_root/default.xex ]; then
  python3 tools/stfs_extract.py "$BJ3_PKG" assets/game_root 2>&1 | tail -4
fi
ls -la assets/game_root | head -25
