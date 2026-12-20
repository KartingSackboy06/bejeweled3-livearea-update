#!/usr/bin/env python3
"""Drawing an emitter's particles in native code (fxdraw_native_block.h; 2026-12-18, NATIVE_REWRITE_PLAN.md): sub_82454FF0 with
the particle transform sub_82454730. After the particle patches, before apply_vita_hot_split.py. Off: nofxd.txt. Check:
fxdcheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fxdraw_native.py'
here = pathlib.Path(__file__).parent
todo = {}
h = root / 'generated/hot/n_82454FF0.h'
s = h.read_text()
if MARK not in s:
    census = '++g_bj3_fx_cur->emitters;  // apply_vita_fx_census.py\n'
    sprite = '\tctx.lr = 0x824555C0;\n'
    if s.count(census) != 1 or s.count(sprite) != 1 or s.count('#pragma once\n') != 1:
        sys.exit('fxdraw_native: anchors not found once in n_82454FF0.h')
    s = s.replace(census, census + f'  if (::bejeweled3::fxdraw::Hook(ctx, base)) return;  // {MARK}\n')
    s = s.replace(sprite, f'\t::bejeweled3::fxdraw::Captured(base, l_r3.u32, l_r4.u32, l_r5.u32, l_r6.u32, r30.u32);  // {MARK}\n' + sprite)
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_fxdraw_native.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode reports (fxdcheck.txt)
void Bj3FxDrawReport(uint64_t sprites, uint64_t bad, const char* what, float want, float got) {{
  if (what) REXLOG_INFO("[fxdcheck] MISMATCH {{}}: game {{}}, native {{}} (sprite {{}})", what, want, got, sprites);
  else REXLOG_INFO("[fxdcheck] {{}} sprites, {{}} wrong, {{}} drawn by one side only (opacity rounding)", sprites, bad, want);
}}
'''
dst = root / 'generated/hot/bj3_fxdraw_native.h'
if not dst.exists() or dst.read_text() != (here / 'fxdraw_native_block.h').read_text():
    shutil.copyfile(here / 'fxdraw_native_block.h', dst)
for p, s in todo.items():
    p.write_text(s)
    print('fxdraw_native:', p.name)
