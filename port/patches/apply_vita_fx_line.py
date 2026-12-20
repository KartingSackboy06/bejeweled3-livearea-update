#!/usr/bin/env python3
"""New particles on a line of points, fxline_native_block.h (2026-12-20, NATIVE_REWRITE_PLAN.md). After apply_vita_quest.py and apply_vita_particle_rng.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fx_line.py'
src = (pathlib.Path(__file__).parent / 'fxline_native_block.h').read_text()
dst = root / 'generated/hot/bj3_fxline_native.h'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('fx line:', dst.name)
f = next(f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82453CB8)' in f.read_text())
s = f.read_text()
if MARK not in s:
    i = s.index('DEFINE_REX_FUNC(sub_82453CB8)')
    old = '\nloc_82454364:\n'
    j = s.index(old, i)
    if s.count(old) != 1 or 'Bejeweled3FxRand01(ctx, base)' not in s[j:j + 9000]:
        sys.exit('fx line: hook point')
    s = s[:j] + old + f'\tif (::bejeweled3::fxline::Place(ctx, base, r27.u32, r25.u32, f31.f64)) {{ r31.u64 = r27.u32 + 1588u; r26.u64 = 68; goto loc_82454580; }}  // {MARK}\n' + s[j + len(old):]
    s = s.replace('\n', f'\n#include "../hot/bj3_fxline_native.h"  // {MARK}\n', 1)
    f.write_text(s)
    print('fx line:', f.name)
g = root / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
if MARK not in t:
    g.write_text(t.rstrip('\n') + f'''

// {MARK}: check mode report (fxlinecheck.txt)
void Bj3FxLineReport(uint32_t particles, uint32_t measured, uint32_t bad, double want, double got) {{
  if (want != got) REXLOG_INFO("[fxlinecheck] MISMATCH #{{}} at particle {{}}: game piece {{}}, here {{}}", bad, particles, want, got);
  else REXLOG_INFO("[fxlinecheck] {{}} particles on lines, {{}} lines measured, {{}} wrong", particles, measured, bad);
}}
''')
    print('fx line:', g.name)
