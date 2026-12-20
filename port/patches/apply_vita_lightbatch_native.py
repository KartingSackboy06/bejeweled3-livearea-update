#!/usr/bin/env python3
"""The lights on the gems are drawn together after the board's gem loop (lightbatch_native_block.h; 2026-12-19,
NATIVE_REWRITE_PLAN.md). Off: nolightbatch.txt. Check: lightcheck.txt. After apply_vita_gemlight_native.py,
apply_vita_gemlist_native.py and apply_vita_board_alpha.py, before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_lightbatch_native.py'
here = pathlib.Path(__file__).parent
hot = root / 'generated/hot'
todo = {}


def patch(p, edits, include):
    s = p.read_text()
    if MARK in s:
        return
    for a, b in edits + ([('#pragma once\n', f'#pragma once\n#include "bj3_lightbatch_native.h"  // {MARK}\n')] if include else []):
        if s.count(a) != 1:
            sys.exit(f'lightbatch_native: {a[:70]!r} found {s.count(a)} times in {p.name}')
        s = s.replace(a, b)
    todo[p] = s


a = '\t::bejeweled3::gemlight::Scope bj3_gemlight_scope;  // apply_vita_gemlight_native.py\n'
loop = '\tif (cr6.lt) goto loc_82A2715C;\n'
patch(hot / 'n_82A26FE8.h', [
    (a, a + f'\t::bejeweled3::lightbatch::Begin(base, ctx.r4.u32);  // {MARK}\n'),
    (loop, loop + f'\t::bejeweled3::lightbatch::Flush(ctx, base, r31.u32, l_r1.u32);  // {MARK}\n'),
], True)
a = '    ctx.r3.u64 = g; ctx.r4.u64 = l.effect + 112; ctx.lr = 0x82A28B74u;\n'
patch(hot / 'bj3_gemlight_native.h', [
    (a, f'    if (lightbatch::Queue(base, g, gem, l.effect)) continue;  // {MARK}\n' + a)], True)
a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
patch(hot / 'n_8240E160.h', [(a, a + f'  ::bejeweled3::lightbatch::Seen(ctx);  // {MARK}\n')], True)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: counts and check mode report (lightcheck.txt)
void Bj3LightBatchReport(uint64_t batches, uint64_t lights, uint64_t direct, uint64_t bad, const char* what, uint32_t where,
                         uint32_t want, uint32_t got) {{
  if (what)
    REXLOG_INFO("[lightbatch] MISMATCH #{{}} in batch {{}}: {{}} {{}}: game {{:08X}}, batch {{:08X}}", bad, batches, what, where, want, got);
  else
    REXLOG_INFO("[lightbatch] {{}} batches, {{}} lights, {{}} drawn by the game's code, {{}} wrong", batches, lights, direct, bad);
}}
'''
dst = hot / 'bj3_lightbatch_native.h'
if not dst.exists() or dst.read_text() != (here / 'lightbatch_native_block.h').read_text():
    shutil.copyfile(here / 'lightbatch_native_block.h', dst)
    print('lightbatch_native:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('lightbatch_native:', p.name)
