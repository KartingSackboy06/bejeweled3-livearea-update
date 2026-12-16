#!/usr/bin/env bash
# The SDK's block codecs, which tools/fetch_thirdparty.py does not fetch: LZ4 1.10.0 and ZXC 0.15.0
# (versions from THIRD_PARTY_NOTICES.md). Run inside WSL.
set -euo pipefail
T="$HOME/bj3vita/sdk/thirdparty"
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
if [ ! -f "$T/lz4/lz4.c" ]; then
  git clone -q --depth 1 --branch v1.10.0 https://github.com/lz4/lz4 "$tmp/lz4"
  mkdir -p "$T/lz4"; cp "$tmp/lz4/lib/"lz4.[ch] "$tmp/lz4/LICENSE" "$T/lz4/" 2>/dev/null || cp "$tmp/lz4/lib/"lz4.[ch] "$T/lz4/"
fi
if [ ! -f "$T/zxc/src/lib/zxc_common.c" ]; then
  git clone -q --depth 1 --branch v0.15.0 https://github.com/hellobertrand/zxc "$tmp/zxc" ||
    git clone -q --depth 1 --branch 0.15.0 https://github.com/hellobertrand/zxc "$tmp/zxc"
  rm -rf "$tmp/zxc/.git"; mkdir -p "$T"; cp -r "$tmp/zxc" "$T/zxc"
fi
ls "$T/lz4" "$T/zxc/src/lib" | head -20
