#!/usr/bin/env python3
"""Diamond Mine's ground drawn by native code (mineground_native_block.h; 2026-12-20, NATIVE_REWRITE_PLAN.md). After apply_vita_mine_place.py. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated'
MARK = 'apply_vita_mine_ground.py'
src = (pathlib.Path(__file__).parent / 'mineground_native_block.h').read_text()
dst = root / 'hot/bj3_mineground_native.h'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('mine_ground:', dst.name)
p = next(f for f in (root / 'default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_829E8610)' in f.read_text())
s = p.read_text()
if 'mineground::Ground(' not in s:
    start = '\nloc_829E87F0:\n'
    end = '\tif (cr6.lt) goto loc_829E87F0;\n'
    if s.count(start) != 1 or s.count(end) != 1:
        sys.exit(f'mine_ground: hook points ({s.count(start)}, {s.count(end)})')
    s = s.replace(start, f'\n\tif (::bejeweled3::mineground::Ground(ctx, base, r16.u32, r20.u32, r31.u32)) goto bj3_ground_drawn;  // {MARK}{start}')
    s = s.replace(end, end + f'bj3_ground_drawn:  // {MARK}\n')
    s = s.replace('\n', f'\n#include "../hot/bj3_mineground_native.h"  // {MARK}\n', 1)
    p.write_text(s)
    print('mine_ground: sub_829E8610', p.name)
