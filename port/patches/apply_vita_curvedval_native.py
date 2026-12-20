#!/usr/bin/env python3
"""Native PopCap CurvedVal evaluation (curvedval_native_block.h, 2026-12-18, NATIVE_GFX_PLAN.md status log).
The generated hot copies n_82420BD8.h (GetOutVal), n_8241DFB0.h (GetInVal) and n_82420720.h (Curve) call
bejeweled3::cv::Hook* first; the recompiled body runs when it returns false (ux0:data/bejeweled3/nocv.txt, or the
table+spline case). Check mode: ux0:data/bejeweled3/cvcheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_curvedval_native.py'
here = pathlib.Path(__file__).parent
shutil.copyfile(here / 'curvedval_native_block.h', root / 'generated/hot/bj3_curvedval_native.h')
for addr, hook in (('82420BD8', 'HookOutVal'), ('8241DFB0', 'HookInVal'), ('82420720', 'HookCurve')):
    h = root / 'generated/hot' / f'n_{addr}.h'
    s = h.read_text()
    if MARK in s: continue
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit(f'curvedval_native: n_{addr} Native() not found once')
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_curvedval_native.h"  // {MARK}\n', 1)
    i = s.index(a) + len(a)
    # after the Stage 0 census line if there is one, so the census also times the native path
    census = '  BJ3_STAGE0_PART('
    if s.startswith(census, i): i = s.index('\n', i) + 1
    s = s[:i] + f'  if (::bejeweled3::cv::{hook}(ctx, base)) return;  // {MARK}\n' + s[i:]
    h.write_text(s); print('curvedval_native:', h.name)

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += ('\n// ' + MARK + ': check mode report (ux0:data/bejeweled3/cvcheck.txt)\n'
          'void Bj3CurvedValCheckReport(uint64_t calls, uint64_t bad, uint32_t first_mode, uint32_t first_cv, uint64_t want,\n'
          '                             uint64_t got) {\n'
          '  if (first_cv)\n'
          '    REXLOG_INFO("[cvcheck] MISMATCH #{} at call {}: cv {:08X} kind/pingpong {:04X} want {:016X} got {:016X}", bad,\n'
          '                calls, first_cv, first_mode, want, got);\n'
          '  else\n'
          '    REXLOG_INFO("[cvcheck] {} CurvedVal calls checked, {} mismatches", calls, bad);\n'
          '}\n')
    g.write_text(s); print('curvedval_native: frame_hooks')
