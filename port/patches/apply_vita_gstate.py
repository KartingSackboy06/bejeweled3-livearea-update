#!/usr/bin/env python3
"""Graphics::PushState / PopState in native code (gstate_native_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md). Before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

hot = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/hot'
MARK = 'apply_vita_gstate.py'
src = (pathlib.Path(__file__).parent / 'gstate_native_block.h').read_text()
dst = hot / 'bj3_gstate_native.h'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('gstate:', dst.name)
for addr, fn in {'8240F188': 'Push', '8240F248': 'Pop'}.items():
    h = hot / f'n_{addr}.h'
    s = h.read_text()
    if MARK in s:
        continue
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'gstate: {h.name}: Native() not found once')
    s = s.replace(a, a + f'  if (::bejeweled3::gstate::{fn}(ctx, base)) return;  // {MARK}\n')
    h.write_text(s.replace('#pragma once\n', f'#pragma once\n#include "bj3_gstate_native.h"  // {MARK}\n', 1))
    print('gstate:', h.name)
