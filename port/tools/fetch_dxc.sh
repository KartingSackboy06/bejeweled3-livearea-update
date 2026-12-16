#!/usr/bin/env bash
# Microsoft's DirectX Shader Compiler for Linux x64 (XenosRecomp links it; the bejeweled3-nx tree leaves the
# binaries out). Run inside WSL.
set -euo pipefail
D="$HOME/bj3vita/app/thirdparty/reblue-XenosRecomp/thirdparty/dxc-bin"
[ -f "$D/lib/x64/libdxcompiler.so" ] && { echo "dxc already present"; exit 0; }
tmp="$(mktemp -d)"; trap 'rm -rf "$tmp"' EXIT
# -k: the company proxy re-signs HTTPS (user's choice to skip verification)
url=$(curl -ksSL https://api.github.com/repos/microsoft/DirectXShaderCompiler/releases/latest |
      python3 -c "import json,sys;r=json.load(sys.stdin);print(next(a['browser_download_url'] for a in r['assets'] if a['name'].startswith('linux_dxc') and a['name'].endswith('.tar.gz')))")
echo "fetching $url"
curl -ksSL "$url" -o "$tmp/dxc.tgz"
mkdir -p "$tmp/x" && tar -xzf "$tmp/dxc.tgz" -C "$tmp/x"
mkdir -p "$D/lib/x64" "$D/bin/x64"
cp "$(find "$tmp/x" -name 'libdxcompiler.so*' | head -1)" "$D/lib/x64/libdxcompiler.so"
lib_dxil="$(find "$tmp/x" -name 'libdxil.so*' | head -1)"; [ -n "$lib_dxil" ] && cp "$lib_dxil" "$D/lib/x64/libdxil.so"
cp "$(find "$tmp/x" -path '*bin/dxc' | head -1)" "$D/bin/x64/dxc-linux"
chmod +x "$D/bin/x64/dxc-linux"
LD_LIBRARY_PATH="$D/lib/x64" "$D/bin/x64/dxc-linux" --version
