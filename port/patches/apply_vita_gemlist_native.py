#!/usr/bin/env python3
"""Hyperspace (level entry): the 3D gems drawn as one list, sub_829BB4E8 (gemlist_native_block.h; 2026-12-18,
NATIVE_REWRITE_PLAN.md). Runs after apply_vita_hyper_native.py and apply_vita_state_native.py. Off: nogemlist.txt.
Check: gemlistcheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_gemlist_native.py'
here = pathlib.Path(__file__).parent
for need in ('bj3_hyper_native.h', 'bj3_state_native.h'):
    if not (root / 'generated/hot' / need).exists():
        sys.exit(f'gemlist_native: {need} is missing, run its apply script first')
HOOKS = {'829BB4E8': 'if (::bejeweled3::gemlist::HookList(ctx, base)) return;', '8255F3D0': 'if (::bejeweled3::gemlist::OnDraw(ctx, base)) { ctx.r3.u64 = 0; return; }'}
todo = {}
for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    s = old = p.read_text()
    for addr, code in HOOKS.items():
        a = f'DEFINE_REX_FUNC(sub_{addr}) {{\n\tREX_FUNC_PROLOGUE();\n'
        if a not in s:
            continue
        HOOKS[addr] = None
        s = s.replace(f'\t::bejeweled3::gemlist::OnDraw(ctx, base);  // {MARK}\n', f'\t{code}  // {MARK}\n')  # an earlier form
        if a + '\t' + code not in s:
            s = s.replace(a, f'#include "../hot/bj3_gemlist_native.h"  // {MARK}\n{a}\t{code}  // {MARK}\n', 1)
    HOOKS = {k: v for k, v in HOOKS.items() if v}
    if s != old:
        todo[p] = s
if HOOKS:
    sys.exit(f'gemlist_native: not found: {list(HOOKS)}')
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (gemlistcheck.txt)
void Bj3GemListReport(uint64_t lists, uint64_t draws, uint64_t bad, const char* what, uint32_t draw, uint32_t where, uint32_t want,
                      uint32_t got) {{
  if (what)
    REXLOG_INFO("[gemlist] MISMATCH #{{}} in list {{}}, draw {{}}: {{}} {{}}: want {{:08X}} got {{:08X}}", bad, lists, draw, what, where, want, got);
  else
    REXLOG_INFO("[gemlist] {{}} lists, {{}} draws checked ({{}} of them native), {{}} mismatches", lists, draws, draw, bad);
}}
'''
dst = root / 'generated/hot/bj3_gemlist_native.h'
if not dst.exists() or dst.read_text() != (here / 'gemlist_native_block.h').read_text():
    shutil.copyfile(here / 'gemlist_native_block.h', dst)
    print('gemlist_native:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('gemlist_native:', p.name)
