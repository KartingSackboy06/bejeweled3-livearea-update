#!/usr/bin/env python3
"""The board's opacity is worked out once per board drawing (boardalpha_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md).
Off: noboardalpha.txt. Check: alphacheck.txt. After apply_vita_gemlight_native.py, before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_board_alpha.py'
here = pathlib.Path(__file__).parent
todo = {}
NATIVE = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
for name, a, line in (
        ('n_82A0F718.h', NATIVE, '  if (::bejeweled3::boardalpha::Hook(ctx, [&] { Native(ctx, base); })) return;'),
        ('n_82A26FE8.h', '\t::bejeweled3::gemlight::Scope bj3_gemlight_scope;  // apply_vita_gemlight_native.py\n',
         '\t::bejeweled3::boardalpha::Scope bj3_boardalpha_scope;')):
    p = root / 'generated/hot' / name
    s = p.read_text()
    if MARK in s:
        continue
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'board_alpha: anchor not found once in {name}')
    s = s.replace(a, a + f'{line}  // {MARK}\n')
    todo[p] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_boardalpha.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (alphacheck.txt)
void Bj3BoardAlphaReport(uint64_t kept, uint64_t bad, uint64_t want, uint64_t got) {{
  if (want != got)
    REXLOG_INFO("[alphacheck] MISMATCH #{{}} at answer {{}}: game {{:016X}}, kept {{:016X}}", bad, kept, want, got);
  else
    REXLOG_INFO("[alphacheck] {{}} kept answers, {{}} wrong", kept, bad);
}}
'''
dst = root / 'generated/hot/bj3_boardalpha.h'
if not dst.exists() or dst.read_text() != (here / 'boardalpha_block.h').read_text():
    shutil.copyfile(here / 'boardalpha_block.h', dst)
    print('board_alpha:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('board_alpha:', p.name)
