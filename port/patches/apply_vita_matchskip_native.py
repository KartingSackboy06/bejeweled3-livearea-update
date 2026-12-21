#!/usr/bin/env python3
"""The board's match search sub_82A2A038 is left out while no three neighbours have the same colour
(matchskip_native_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md). Off: nomatchskip.txt. Check: matchcheck.txt.
Before apply_vita_hot_split.py. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_matchskip_native.py'
here = pathlib.Path(__file__).parent
todo = {}
# The hot copy is the body that runs (a hook in generated/default would never be reached).
h = root / 'generated/hot/n_82A2A038.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit('matchskip_native: Native() not found once in n_82A2A038.h')
    s = s.replace(a, a + f'  if (::bejeweled3::matchskip::Hook(ctx, base)) return;  // {MARK}\n')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_matchskip_native.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode report (matchcheck.txt)
void Bj3MatchSkipReport(uint64_t calls, uint64_t skipped, uint64_t by_state, uint64_t bad, const char* what, uint32_t where,
                        uint32_t want, uint32_t got) {{
  if (what)
    REXLOG_INFO("[matchcheck] MISMATCH #{{}} at call {{}}: {{}} +{{}}: game {{:08X}}, expected {{:08X}}", bad, calls, what, where, want, got);
  else
    REXLOG_INFO("[matchcheck] {{}} searches, {{}} without a possible match ({{}} of them by gem state), {{}} wrong", calls, skipped,
                by_state, bad);
}}
'''
dst = root / 'generated/hot/bj3_matchskip_native.h'
if not dst.exists() or dst.read_text() != (here / 'matchskip_native_block.h').read_text():
    shutil.copyfile(here / 'matchskip_native_block.h', dst)
    print('matchskip_native:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('matchskip_native:', p.name)
