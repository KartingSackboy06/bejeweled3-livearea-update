#!/usr/bin/env python3
"""The hidden main menu updates at one eighth of the rate during play (menuidle_block.h; 2026-12-19,
NATIVE_REWRITE_PLAN.md). Off: nomenuidle.txt. Check: menucheck.txt. Before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_menu_idle.py'
here = pathlib.Path(__file__).parent
todo = {}
h = root / 'generated/hot/n_82990EB8.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit('menu_idle: Native() not found once in n_82990EB8.h')
    s = s.replace(a, a + f'  if (::bejeweled3::menuidle::Hook(ctx, base, [&] {{ Native(ctx, base); }})) return;  // {MARK}\n')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_menuidle.h"  // {MARK}\n', 1)
a = 'DEFINE_REX_FUNC(sub_8298C588) {\n\tREX_FUNC_PROLOGUE();\n'
hits = [p for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')) if 'DEFINE_REX_FUNC(sub_8298C588) {' in p.read_text()]
if len(hits) != 1:
    sys.exit(f'menu_idle: sub_8298C588 found in {len(hits)} files')
s = hits[0].read_text()
if MARK not in s:
    if s.count(a) != 1:
        sys.exit('menu_idle: the start of sub_8298C588 was not found once')
    s = s.replace(a, f'#include "../hot/bj3_menuidle.h"  // {MARK}\n' + a + f'\t::bejeweled3::menuidle::Drawn();  // {MARK}\n')
    todo[hits[0]] = s
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (menucheck.txt)
void Bj3MenuIdleReport(uint64_t updates, uint64_t idle, const char* words) {{
  REXLOG_INFO("[menucheck] {{}} updates, {{}} while hidden; words changed (object+offset:times){{}}", updates, idle, words);
}}
'''
dst = root / 'generated/hot/bj3_menuidle.h'
if not dst.exists() or dst.read_text() != (here / 'menuidle_block.h').read_text():
    shutil.copyfile(here / 'menuidle_block.h', dst)
    print('menu_idle:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('menu_idle:', p.name)
