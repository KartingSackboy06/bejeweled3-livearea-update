#!/usr/bin/env python3
"""Native update of plain gems, sub_82993608 (gemupd_native_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md).
Off: nogemupd.txt. Check: gemupdcheck.txt. After apply_vita_fx_spawn.py, before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_gemupd_native.py'
here = pathlib.Path(__file__).parent
todo = {}
h = root / 'generated/hot/n_82993608.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit('gemupd_native: Native() not found once in n_82993608.h')
    s = s.replace(a, a + f'  if (::bejeweled3::gemupd::Hook(ctx, base, [&] {{ Native(ctx, base); }})) return;  // {MARK}\n')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_gemupd_native.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (gemupdcheck.txt)
void Bj3GemUpdReport(uint64_t calls, uint64_t plain, uint64_t bad, uint32_t where, uint32_t want, uint32_t got) {{
  if (where)
    REXLOG_INFO("[gemupdcheck] MISMATCH #{{}} at call {{}}: gem +{{}}: game {{:08X}}, native {{:08X}}", bad, calls, where - 1, want, got);
  else
    REXLOG_INFO("[gemupdcheck] {{}} gem updates, {{}} plain, {{}} wrong", calls, plain, bad);
}}
'''
dst = root / 'generated/hot/bj3_gemupd_native.h'
if not dst.exists() or dst.read_text() != (here / 'gemupd_native_block.h').read_text():
    shutil.copyfile(here / 'gemupd_native_block.h', dst)
    print('gemupd_native:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('gemupd_native:', p.name)
