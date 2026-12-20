#!/usr/bin/env python3
"""Native "gem is still" board tests (sub_82A161E0, sub_82A18E28), gemstill_native_block.h (2026-12-18,
NATIVE_REWRITE_PLAN.md). Game logic: exact, with a check mode (ux0:data/bejeweled3/stillcheck.txt) that compares every
82A161E0 answer with the recompiled function's; nostill.txt turns the native ones off. Runs after
apply_vita_curvedval_native.py. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_gemstill_native.py'
here = pathlib.Path(__file__).parent
if not (root / 'generated/hot/bj3_curvedval_native.h').exists(): sys.exit('gemstill_native: run apply_vita_curvedval_native.py first')
dst = root / 'generated/hot/bj3_gemstill_native.h'
if not dst.exists() or dst.read_text() != (here / 'gemstill_native_block.h').read_text():
    shutil.copyfile(here / 'gemstill_native_block.h', dst)
for addr, hook in (('82A161E0', 'HookStill'), ('82A18E28', 'HookAllStill')):
    h = root / f'generated/hot/n_{addr}.h'
    s = h.read_text()
    if MARK in s: continue
    i = s.index('inline void Native(PPCContext& ctx, uint8_t* base) {\n')
    a = '\tREX_FUNC_PROLOGUE();\n'
    j = s.index(a, i) + len(a)
    s = s[:j] + f'\tif (::bejeweled3::gemstill::{hook}(ctx, base)) return;  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_gemstill_native.h"  // {MARK}\n', 1)
    h.write_text(s); print('gemstill_native:', h.name)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += ('\n// ' + MARK + ': check mode report (ux0:data/bejeweled3/stillcheck.txt)\n'
          'void Bj3GemStillCheckReport(uint64_t calls, uint64_t bad, uint32_t gem, uint32_t want, uint32_t got) {\n'
          '  if (gem)\n'
          '    REXLOG_INFO("[stillcheck] MISMATCH #{} at call {}: gem {:08X} want {} got {}", bad, calls, gem, want, got);\n'
          '  else\n'
          '    REXLOG_INFO("[stillcheck] {} calls checked, {} of them resting gems (short way), {} mismatches", calls, want, bad);\n'
          '}\n')
    g.write_text(s); print('gemstill_native: frame_hooks')
else:  # the report of 2026-12-18 had no count of the short way
    n = s.replace('"[stillcheck] {} calls checked, {} mismatches", calls, bad)',
                  '"[stillcheck] {} calls checked, {} of them resting gems (short way), {} mismatches", calls, want, bad)')
    if n != s: g.write_text(n); print('gemstill_native: frame_hooks (report)')
MARK2 = MARK + ' (82A18D40)'
hits = [p for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')) if 'DEFINE_REX_FUNC(sub_82A18D40) {' in p.read_text()]
if len(hits) != 1: sys.exit(f'gemstill_native: sub_82A18D40 found in {len(hits)} files')
s = hits[0].read_text()
a = 'DEFINE_REX_FUNC(sub_82A18D40) {\n\tREX_FUNC_PROLOGUE();\n'
if MARK2 not in s:
    if s.count(a) != 1: sys.exit('gemstill_native: the start of sub_82A18D40 was not found once')
    s = s.replace(a, f'#include "../hot/bj3_gemstill_native.h"  // {MARK2}\n' + a + f'\tif (::bejeweled3::gemstill::HookMostStill(ctx, base)) return;  // {MARK2}\n')
    hits[0].write_text(s); print('gemstill_native:', hits[0].name)
s = g.read_text()
if MARK2 not in s:
    s += ('\n// ' + MARK2 + ': check mode report (stillcheck.txt)\n'
          'void Bj3GemMostStillReport(uint64_t calls, uint64_t yes, uint64_t bad, uint32_t want, uint32_t got) {\n'
          '  if (want != got)\n'
          '    REXLOG_INFO("[moststillcheck] MISMATCH #{} at call {}: game {}, native {}", bad, calls, want, got);\n'
          '  else\n'
          '    REXLOG_INFO("[moststillcheck] {} calls, {} times yes, {} wrong", calls, yes, bad);\n'
          '}\n')
    g.write_text(s); print('gemstill_native: frame_hooks (82A18D40)')
