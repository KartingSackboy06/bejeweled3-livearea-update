#!/usr/bin/env python3
"""Diamond Mine's dig items: masks, sparkles and clearing rectangles of all items drawn together after the board's piece
loop (orebatch_native_block.h; 2026-12-21, NATIVE_REWRITE_PLAN.md). Off: nooreb.txt. After apply_vita_lightbatch_native.py,
before apply_vita_hot_split.py. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_ore_batch.py'
here = pathlib.Path(__file__).parent
hot = root / 'generated/hot'
todo = {}

dst = hot / 'bj3_orebatch_native.h'
if not dst.exists() or dst.read_text() != (here / 'orebatch_native_block.h').read_text():
    shutil.copyfile(here / 'orebatch_native_block.h', dst)
    print('ore_batch:', dst.name)

h = hot / 'n_82A26FE8.h'
s = h.read_text()
if MARK not in s:
    loop = '\nloc_82A2715C:\n'
    flush = '\t::bejeweled3::lightbatch::Flush(ctx, base, r31.u32, l_r1.u32);  // apply_vita_lightbatch_native.py\n'
    if s.count(loop) != 1 or s.count(flush) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'ore_batch: n_82A26FE8 hook points ({s.count(loop)}, {s.count(flush)})')
    s = s.replace(loop, f'\n\t::bejeweled3::orebatch::Begin();  // {MARK}{loop}')
    s = s.replace(flush, f'\t::bejeweled3::orebatch::Flush(ctx, base, l_r1.u32);  // {MARK}\n' + flush)
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_orebatch_native.h"  // {MARK}\n', 1)

p = next(f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_829F9FE0)' in f.read_text())
s = p.read_text()
if MARK not in s:
    a = 'DEFINE_REX_FUNC(sub_829F9FE0) {\n\tREX_FUNC_PROLOGUE();\n'
    if s.count(a) != 1:
        sys.exit('ore_batch: sub_829F9FE0 not found once')
    s = s.replace(a, a + f'\tif (::bejeweled3::orebatch::Hook(ctx, base)) return;  // {MARK}\n')
    todo[p] = s.replace('\n', f'\n#include "../hot/bj3_orebatch_native.h"  // {MARK}\n', 1)

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: counts
void Bj3OreBatchReport(uint64_t flushes, uint64_t items, uint64_t layers, uint64_t sparkles) {{
  REXLOG_INFO("[orebatch] {{}} batches: {{}} items, {{}} layers, {{}} sparkles", flushes, items, layers, sparkles);
}}
'''
for p, s in todo.items():
    p.write_text(s)
    print('ore_batch:', p.name)
