#!/usr/bin/env python3
"""One step of an emitter's particles in native code, sub_8245AAD8 (fxstep_native_block.h; 2026-12-18,
NATIVE_REWRITE_PLAN.md). After apply_vita_particle_rng.py and apply_vita_fxdraw_native.py, before apply_vita_hot_split.py.
Off: nofxs.txt. Check: fxscheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fxstep_native.py'
here = pathlib.Path(__file__).parent
if not (root / 'generated/hot/bj3_fxdraw_native.h').exists():
    sys.exit('fxstep_native: run apply_vita_fxdraw_native.py first')
todo = {}
h = root / 'generated/hot/n_8245AAD8.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    census = '  BJ3_STAGE0_PART("particle update");  // apply_vita_gfx_census.py\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit('fxstep_native: Native() not found once in n_8245AAD8.h')
    at = a + census if a + census in s else a
    s = s.replace(at, at + f'  if (::bejeweled3::fxstep::Hook(ctx, base)) return;  // {MARK}\n')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_fxstep_native.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if 'uint32_t g_fx_rand' not in s:
    sys.exit('fxstep_native: run apply_vita_particle_rng.py first')
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode (fxscheck.txt)
uint32_t Bj3FxRandState(const uint32_t* set) {{
  const uint32_t now = g_fx_rand;
  if (set) g_fx_rand = *set;
  return now;
}}
void Bj3FxStepReport(uint64_t lists, uint64_t particles, uint64_t bad, uint64_t skipped, const char* what, uint32_t flags, float want,
                     float got) {{
  if (what)
    REXLOG_INFO("[fxscheck] MISMATCH #{{}} in list {{}}: {{}}: game {{}}, native {{}} (flags {{}})", bad, lists, what, want, got, flags);
  else
    REXLOG_INFO("[fxscheck] {{}} lists, {{}} particles checked, {{}} wrong; {{}} lists left to the game's code", lists, particles, bad, skipped);
}}
'''
dst = root / 'generated/hot/bj3_fxstep_native.h'
if not dst.exists() or dst.read_text() != (here / 'fxstep_native_block.h').read_text():
    shutil.copyfile(here / 'fxstep_native_block.h', dst)
    print('fxstep_native:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('fxstep_native:', p.name)
