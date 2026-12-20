#!/usr/bin/env python3
"""Native drawing of plain gems, sub_82A32330 (gemdraw_native_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md).
Off: nogemdraw.txt. Check: gemdrawcheck.txt. After apply_vita_gemstill_native.py and apply_vita_lightbatch_native.py,
before apply_vita_hot_split.py. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_gemdraw_native.py'
here = pathlib.Path(__file__).parent
todo = {}
for name, line in (('n_82A32330.h', 'if (::bejeweled3::gemdraw::Hook(ctx, base, [&] { Native(ctx, base); })) return;'),
                   ('n_8240E160.h', '::bejeweled3::gemdraw::Seen(ctx, base);')):
    h = root / 'generated/hot' / name
    s = h.read_text()
    if MARK in s:
        continue
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'gemdraw_native: Native() not found once in {name}')
    s = s.replace(a, a + f'  {line}  // {MARK}\n')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_gemdraw_native.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (gemdrawcheck.txt)
void Bj3GemDrawReport(uint64_t gems, uint64_t plain, uint64_t hidden, uint64_t bad, const char* what, uint32_t want, uint32_t got) {{
  if (what)
    REXLOG_INFO("[gemdrawcheck] MISMATCH #{{}} at gem {{}}: {{}}: game {{:08X}}, native {{:08X}}", bad, gems, what, want, got);
  else
    REXLOG_INFO("[gemdrawcheck] {{}} gems drawn, {{}} plain ({{}} of them invisible), {{}} wrong", gems, plain, hidden, bad);
}}
void Bj3GemDrawReasons(const uint64_t* why, uint64_t bolts, uint64_t waves) {{
  REXLOG_INFO("[gemdrawcheck] left to the game: flags {{}}, no colour {{}}, +10040 {{}}, +10524 {{}}, no device {{}}, spinning {{}}, bar {{}}, collecting {{}}, swap {{}}, size {{}}; plain with lightning {{}}, with the wave {{}}",
              why[1], why[2], why[3], why[4], why[5], why[6], why[7], why[8], why[9], why[10], bolts, waves);
}}
'''
dst = root / 'generated/hot/bj3_gemdraw_native.h'
if not dst.exists() or dst.read_text() != (here / 'gemdraw_native_block.h').read_text():
    shutil.copyfile(here / 'gemdraw_native_block.h', dst)
    print('gemdraw_native:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('gemdraw_native:', p.name)
