#!/usr/bin/env python3
"""Triangles into the batch, cutting at the clip edges, copying a curve, "%d" strings in native code (small_native_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md).
Before apply_vita_hot_split.py. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated'
MARK = 'apply_vita_small_native.py'
src = (pathlib.Path(__file__).parent / 'small_native_block.h').read_text()
dst = root / 'hot/bj3_small_native.h'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('small:', dst.name)
h = root / 'hot/n_82566510.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit('small: n_82566510.h: Native() not found once')
    s = s.replace(a, a + f'  if (::bejeweled3::small::Triangles(ctx, base)) return;  // {MARK}\n')
    h.write_text(s.replace('#pragma once\n', f'#pragma once\n#include "bj3_small_native.h"  // {MARK}\n', 1))
    print('small:', h.name)
for func, name in (('sub_825411F0', 'CurveCopy'), ('sub_825650A0', 'Clip'), ('sub_824231D0', 'Format')):
    a = f'DEFINE_REX_FUNC({func}) {{\n\tREX_FUNC_PROLOGUE();\n'
    p = next((f for f in (root / 'default').glob('bejeweled3_recomp.*.cpp') if a in f.read_text()), None)
    if p is None:
        sys.exit(f'small: {func} not found')
    s = p.read_text()
    if f'small::{name}(' in s:
        continue
    s = s.replace(a, a + f'\tif (::bejeweled3::small::{name}(ctx, base)) return;  // {MARK}\n')
    inc = f'#include "../hot/bj3_small_native.h"  // {MARK}\n'
    if inc not in s:
        s = s.replace('\n', '\n' + inc, 1)
    p.write_text(s)
    print('small:', func, p.name)
