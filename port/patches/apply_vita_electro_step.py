#!/usr/bin/env python3
"""The moving points of the electricity round the time gems (Lightning), native (2026-12-20, NATIVE_REWRITE_PLAN.md): electrostep_native_block.h replaces the inner
loop of sub_829DB530 (up to 12 % of the game thread with several time gems, c32cp): same rules and chances, random numbers from a xorshift.
Off: ux0:data/bejeweled3/noelectrostep.txt. Before apply_vita_hot_split.py. Idempotent."""
import pathlib
import sys

hot = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/hot'
MARK = 'apply_vita_electro_step.py'
src = (pathlib.Path(__file__).parent / 'electrostep_native_block.h').read_text()
h = hot / 'bj3_electrostep.h'
if not h.exists() or h.read_text() != src:
    h.write_text(src)
    print('electro step:', h.name)
p = hot / 'n_829DB530.h'
s = p.read_text()
if MARK not in s:
    old = '\tif (!cr6.gt) goto loc_829DC12C;\n\tr27.s64 = 1;\n\tr28.s64 = r26.s64 + 56;\n'
    if s.count(old) != 1:
        sys.exit('electro step: hook point')
    s = s.replace(old, f'\tif (!cr6.gt) goto loc_829DC12C;\n\tif (::bejeweled3::electrostep::kOn) {{ r23.s64 = ::bejeweled3::electrostep::Points(base, r26.u32, f16.f64); goto loc_829DC12C; }}  // {MARK}\n'
                  '\tr27.s64 = 1;\n\tr28.s64 = r26.s64 + 56;\n')
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_electrostep.h"  // {MARK}\n', 1)
    p.write_text(s)
    print('electro step:', p.name)
if 'electrostep::Rest' not in s:
    old = '\nloc_829DB678:\n'
    if s.count(old) != 1:
        sys.exit('electro step: the bolts')
    s = s.replace(old, f'{old}\tif (::bejeweled3::electrostep::Rest(base, r20.u32, r30.u32)) goto loc_829DC69C;  // {MARK}\n')
    p.write_text(s)
    print('electro step: every second update', p.name)
