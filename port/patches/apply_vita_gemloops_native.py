#!/usr/bin/env python3
"""The board update's loops over the 64 gems (gemloops_native_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md).
Off: nogemloops.txt. Check: gemloopcheck.txt. After apply_vita_curvedval_native.py, before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_gemloops_native.py'
here = pathlib.Path(__file__).parent
BAR = '\tBEJEWELED3_LOOP_BARRIER();\n\tREX_LOOP_BARRIER();\n'
todo = {}
p = root / 'generated/hot/n_82A3E778.h'
s = p.read_text()
if MARK not in s:
    for a, line in (
            ('loc_82A3ECF0:\n' + BAR, 'r29.s64 = ::bejeweled3::gemloops::Skip<::bejeweled3::gemloops::kTimers>(base, r28.u32, r27.u32, r29.s64);'),
            ('loc_82A3EF28:\n' + BAR, 'r16.s64 = ::bejeweled3::gemloops::Skip<::bejeweled3::gemloops::kCountdown>(base, r28.u32, r26.u32, r16.s64);'),
            ('loc_82A3F9DC:\n' + BAR, 'r27.s64 = ::bejeweled3::gemloops::Skip<::bejeweled3::gemloops::kScale>(base, r28.u32, r26.u32, r27.s64);'),
            ('\tf31.f64 = double(REX_LOAD_D_F32(r23.u32, 656));\n', 'if (::bejeweled3::gemloops::Tail(ctx, base, r28.u32)) goto bj3_gemloops_done;'),
            ('\tcr6.compare<int32_t>(r26.s32, 115, xer);\n\tif (cr6.lt) goto loc_82A3FB7C;\n', '::bejeweled3::gemloops::TailDone(base);')):
        if s.count(a) != 1:
            sys.exit(f'gemloops: {a!r} found {s.count(a)} times')
        s = s.replace(a, a + f'\t{line}  // {MARK}\n')
    s = s.replace(f'\t::bejeweled3::gemloops::TailDone(base);  // {MARK}\n', f'\t::bejeweled3::gemloops::TailDone(base);  // {MARK}\nbj3_gemloops_done:\n')
    if s.count('#pragma once\n') != 1:
        sys.exit('gemloops: no single #pragma once')
    todo[p] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_gemloops.h"  // {MARK}\n', 1)
p = root / 'generated/hot/n_82A40A50.h'
old = s = p.read_text()
for a, line in (
        ('loc_82A414AC:\n' + BAR, 'r28.s64 = ::bejeweled3::gemloops::Skip<::bejeweled3::gemloops::kCurves>(base, r29.u32, r27.u32, r28.s64);'),
        ('loc_82A40ECC:\n' + BAR, 'r30.s64 = ::bejeweled3::gemloops::Skip<::bejeweled3::gemloops::kPlain>(base, r29.u32, r28.u32, r30.s64);')):
    if line in s:
        continue
    if s.count(a) != 1:
        sys.exit(f'gemloops: {a!r} found {s.count(a)} times in {p.name}')
    s = s.replace(a, a + f'\t{line}  // {MARK}\n')
if '#include "bj3_gemloops.h"' not in s:
    if s.count('#pragma once\n') != 1:
        sys.exit(f'gemloops: no single #pragma once in {p.name}')
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_gemloops.h"  // {MARK}\n', 1)
if s != old:
    todo[p] = s
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (gemloopcheck.txt)
void Bj3GemLoopsReport(const char* what, uint64_t gems, uint64_t quiet, uint64_t tails, uint64_t moving, uint64_t bad, uint32_t where,
                       uint32_t want, uint32_t got) {{
  if (what)
    REXLOG_INFO("[gemloopcheck] MISMATCH #{{}}: {{}}, gem +{{}}: {{:08X}}, now {{:08X}}", bad, what, where, want, got);
  else
    REXLOG_INFO("[gemloopcheck] {{}} gems looked at, {{}} with nothing to do, {{}} whole passes, {{}} times a gem falling or on a curve, {{}} wrong", gems, quiet, tails, moving, bad);
}}
'''
elif 'times a gem on its way along a curve' in s:  # the first report did not count falling gems
    todo[g] = s.replace('times a gem on its way along a curve', 'times a gem falling or on a curve')
dst = root / 'generated/hot/bj3_gemloops.h'
if not dst.exists() or dst.read_text() != (here / 'gemloops_native_block.h').read_text():
    shutil.copyfile(here / 'gemloops_native_block.h', dst)
    print('gemloops:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('gemloops:', p.name)
