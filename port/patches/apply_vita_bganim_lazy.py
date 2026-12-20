#!/usr/bin/env python3
"""The animated background's parts are worked out once per drawn frame (bganim_block.h; 2026-12-19,
NATIVE_REWRITE_PLAN.md). Off: nobganim.txt. Check: bganimcheck.txt. Before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_bganim_lazy.py'
here = pathlib.Path(__file__).parent
todo = {}
for name, a, line in (
        ('n_8242E3C8.h', 'loc_8242E45C:\n', 'if (::bejeweled3::bganim::Lazy(ctx, base, r30.u32)) goto loc_8242E4A8;'),
        ('n_8242E2C0.h', 'loc_8242E350:\n', '::bejeweled3::bganim::Drawn(base, r30.u32);')):
    # the Draw gets a second line, before it looks at the flag
    p = root / 'generated/hot' / name
    s = p.read_text()
    if MARK in s:
        continue
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'bganim_lazy: {a!r} found {s.count(a)} times in {name}')
    s = s.replace(a, a + f'\t{line}  // {MARK}\n')
    if name == 'n_8242E2C0.h':
        b = '\tl_r11.u64 = REX_LOAD_D_U8(r30.u32, 2981);\n'
        if s.count(b) != 1:
            sys.exit(f'bganim_lazy: the flag test found {s.count(b)} times in {name}')
        s = s.replace(b, f'\t::bejeweled3::bganim::Drawing(base, r30.u32);  // {MARK}\n' + b)
    todo[p] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_bganim.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (bganimcheck.txt)
void Bj3BgAnimReport(uint64_t updates, uint64_t lazy, uint64_t drawn, uint64_t bad, const char* what, uint32_t where,
                     uint32_t want, uint32_t got) {{
  if (what)
    REXLOG_INFO("[bganimcheck] MISMATCH #{{}} at update {{}}: {{}}, part +{{}}: {{:08X}}, now {{:08X}}", bad, updates, what, where, want, got);
  else
    REXLOG_INFO("[bganimcheck] {{}} updates, {{}} left to the drawing, {{}} drawings compared, {{}} wrong", updates, lazy, drawn, bad);
}}
void Bj3BgAnimMoved(uint64_t game, uint64_t same, uint64_t moved, double pixels, uint32_t colour) {{
  REXLOG_INFO("[bganimcheck] {{}} drawings the game walks again itself, {{}} at the same position, {{}} at a later one: there at most {{:.5f}} pixels and {{}} of 255 apart", game, same, moved, pixels, colour);
}}
'''
dst = root / 'generated/hot/bj3_bganim.h'
if not dst.exists() or dst.read_text() != (here / 'bganim_block.h').read_text():
    shutil.copyfile(here / 'bganim_block.h', dst)
    print('bganim_lazy:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('bganim_lazy:', p.name)
