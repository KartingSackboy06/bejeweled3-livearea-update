#!/usr/bin/env python3
"""Letter widths kept (charwidth_native_block.h; 2026-12-20, NATIVE_REWRITE_PLAN.md). Before apply_vita_hot_split.py. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/hot'
MARK = 'apply_vita_char_width.py'
src = (pathlib.Path(__file__).parent / 'charwidth_native_block.h').read_text()
dst = root / 'bj3_charwidth_native.h'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('char_width:', dst.name)
p = root / 'n_82413F98.h'
s = p.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit('char_width: hook point')
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_charwidth_native.h"  // {MARK}\n')
    p.write_text(s.replace(a, a + f'  if (::bejeweled3::charwidth::Get(ctx, base)) return;  // {MARK}\n'))
    print('char_width:', p.name)
