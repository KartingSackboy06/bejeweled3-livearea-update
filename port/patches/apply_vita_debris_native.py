#!/usr/bin/env python3
"""Native shards, glints and flashes of destroyed gems, debris_native_block.h (2026-12-19, NATIVE_REWRITE_PLAN.md).
Hooks: lists 10, 11 and 14 in the effects manager's update (hot n_829DC9A0.h) and drawing (hot n_829DF7D8.h).
Runs after apply_vita_blit_native.py. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_debris_native.py'
here = pathlib.Path(__file__).parent
todo = {}
src = (here / 'debris_native_block.h').read_text()
dst = root / 'generated/hot/bj3_debris_native.h'
if not dst.exists() or dst.read_text() != src: todo[dst] = src
def hook(name, places):
    p = root / 'generated/hot' / name
    s = p.read_text()
    if MARK in s: return
    for anchor, before, after in places:
        if s.count(anchor) != 1: sys.exit(f'debris_native: {name}: {anchor!r} found {s.count(anchor)} times')
        s = s.replace(anchor, before + anchor + after)
    i = s.index('namespace bejeweled3::hot::')
    todo[p] = s[:i] + f'#include "bj3_debris_native.h"  // {MARK}\n' + s[i:]
hook('n_829DC9A0.h', [
    ('loc_829DCC18:\n', '', '\t{ BEJEWELED3_SYNC_OUT(); const bool done = ::bejeweled3::debris::Step(ctx, base, r27.u32, r24.u32); BEJEWELED3_SYNC_IN(); if (done) goto loc_829DD440; }'
                            f'  // {MARK}\n'),
    ('loc_829DD440:\n', '', f'\t::bejeweled3::debris::StepDone(base, r27.u32, r24.u32);  // {MARK}\n')])
hook('n_829DF7D8.h', [
    ('loc_829DF9D4:\n', '', '\t{ BEJEWELED3_SYNC_OUT(); const bool done = ::bejeweled3::debris::Draw(ctx, base, r26.u32, r30.u32, r28.u32, l_r11.u32); BEJEWELED3_SYNC_IN(); if (done) goto loc_829E0D64; }'
                            f'  // {MARK}\n')])
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s.rstrip('\n') + f'''

// {MARK}: report
void Bj3DebrisReport(uint64_t moved, uint64_t left, uint64_t checked, uint64_t bad, uint64_t direct, uint64_t guest, uint64_t lists_left, const char* what, int kind, float want, float got) {{
  REXLOG_INFO("[debris] {{}} moved here, {{}} by the game ({{}} lists); drawn {{}} straight, {{}} by the game; {{}} compared, {{}} wrong{{}}", moved, left, lists_left, direct, guest, checked, bad,
              what ? fmt::format(": kind {{}} {{}} want {{}} got {{}}", kind, what, want, got) : std::string());
}}
'''
for p, s in todo.items():
    p.write_text(s)
    print('debris_native:', p.name)
