#!/usr/bin/env python3
"""Butterflies: every butterfly drawn from a record, all of them together after the board's piece loop (bflykeep_block.h;
2026-12-22, NATIVE_REWRITE_PLAN.md). Off: nobflykeep.txt. After apply_vita_ore_batch.py, before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_bfly_keep.py'
here = pathlib.Path(__file__).parent
hot = root / 'generated/hot'
todo = {}

dst = hot / 'bj3_bflykeep.h'
if not dst.exists() or dst.read_text() != (here / 'bflykeep_block.h').read_text():
    shutil.copyfile(here / 'bflykeep_block.h', dst)
    print('bfly_keep:', dst.name)


def one(s, a, b, what):
    if s.count(a) != 1:
        sys.exit(f'bfly_keep: {what}: found {s.count(a)} times')
    return s.replace(a, b)


h = hot / 'n_82A32330.h'
s = h.read_text()
if MARK not in s:
    a = ('loc_82A32788:\n\tl_r10.u64 = (l_r11.u32 & 0x80u);\n\tcr6.compare<uint32_t>(l_r10.u32, 0, xer);\n'
         '\tif (cr6.eq) goto loc_82A32A40;\n')
    s = one(s, a, a + '\t{ ctx.r1 = l_r1;  // ' + MARK + '\n'
            '\t  const int bfk = ::bejeweled3::bflykeep::Piece(ctx, base, r29.u32, r30.u32, r23.s32, r24.s32, r26.u32, r27.u32, f23.f64, f25.f64, f27.f64, f28.f64);\n'
            '\t  if (bfk == 1) { BEJEWELED3_SYNC_IN(); r18.u64 = REX_LOAD_D_U32(r31.u32, 96); r19.u64 = REX_LOAD_D_U32(r31.u32, 112); goto loc_82A32A70; } }\n',
            'branch start')
    a = ('\tctx.lr = 0x82A32A34;\n')
    i = s.index(a)
    j = s.index('\tgoto loc_82A32A70;\n', i)
    s = s[:j] + f'\t::bejeweled3::bflykeep::End(base, r29.u32);  // {MARK}\n' + s[j:]
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_bflykeep.h"  // {MARK}\n', 1)

h = hot / 'n_82A26FE8.h'
s = h.read_text()
if MARK not in s:
    b = '\t::bejeweled3::orebatch::Begin();  // apply_vita_ore_batch.py\n'
    s = one(s, b, b + f'\t::bejeweled3::bflykeep::Begin();  // {MARK}\n', 'piece loop start')
    f = '\t::bejeweled3::lightbatch::Flush(ctx, base, r31.u32, l_r1.u32);  // apply_vita_lightbatch_native.py\n'
    s = one(s, f, f'\t::bejeweled3::bflykeep::Flush(ctx, base, l_r1.u32);  // {MARK}\n' + f, 'piece loop end')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_bflykeep.h"  // {MARK}\n', 1)

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: counts
void Bj3BflyKeepStats(const char* line) {{ REXLOG_INFO("{{}}", line); }}
'''
for p, s in todo.items():
    p.write_text(s)
    print('bfly_keep:', p.name)
