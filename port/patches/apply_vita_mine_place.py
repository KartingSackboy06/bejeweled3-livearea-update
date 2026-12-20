#!/usr/bin/env python3
"""Where the board's cells are, in native code (mineplace_native_block.h; 2026-12-20, NATIVE_REWRITE_PLAN.md). Before apply_vita_hot_split.py. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated'
MARK = 'apply_vita_mine_place.py'
src = (pathlib.Path(__file__).parent / 'mineplace_native_block.h').read_text()
dst = root / 'hot/bj3_mineplace_native.h'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('mine_place:', dst.name)
for func, name in (('sub_82976368', 'PlaceY'), ('sub_829763C0', 'PlaceX'), ('sub_829E76D8', 'DigY')):
    a = f'DEFINE_REX_FUNC({func}) {{\n\tREX_FUNC_PROLOGUE();\n'
    p = next((f for f in (root / 'default').glob('bejeweled3_recomp.*.cpp') if a in f.read_text()), None)
    if p is None:
        sys.exit(f'mine_place: {func} not found')
    s = p.read_text()
    if f'mineplace::{name}(' in s:
        continue
    s = s.replace(a, a + f'\tif (::bejeweled3::mineplace::{name}(ctx, base)) return;  // {MARK}\n')
    inc = f'#include "../hot/bj3_mineplace_native.h"  // {MARK}\n'
    if inc not in s:
        s = s.replace('\n', '\n' + inc, 1)
    p.write_text(s)
    print('mine_place:', func, p.name)
