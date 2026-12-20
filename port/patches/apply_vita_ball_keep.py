#!/usr/bin/env python3
"""The menus' crystal balls (829FEE20) drawn in full 12 times a second and replayed in between (ball_keep_block.h;
2026-12-19, NATIVE_REWRITE_PLAN.md). After apply_vita_text_cache.py and apply_vita_ball_mesh.py. Off: noballkeep.txt;
check: ballkeepcheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_ball_keep.py'
here = pathlib.Path(__file__).parent
todo = {}


def one(s, a, b):
    if s.count(a) != 1:
        sys.exit(f'ball_keep: {a!r} found {s.count(a)} times')
    return s.replace(a, b)


h = root / 'generated/hot/bj3_ball_keep.h'
text = (here / 'ball_keep_block.h').read_text()
if not h.exists() or h.read_text() != text:
    todo[h] = text

# compiled with the string drawing, like the boxes
h = root / 'generated/hot/n_82414668.h'
s = h.read_text()
if MARK not in s:
    todo[h] = s.rstrip('\n') + f'\n\n#include "bj3_ball_keep.h"  // {MARK}\n'

h = root / 'generated/hot/n_829FEE20.h'
s = h.read_text()
if MARK not in s:
    s = one(s, '#pragma once\n', f'''#pragma once
int Bejeweled3BallBegin(PPCContext& ctx, uint8_t* base, uint32_t widget, uint32_t g);  // {MARK}
void Bejeweled3BallEnd(uint8_t* base, uint32_t g);
void Bejeweled3BallDone(uint8_t* base, uint32_t g);
''')
    s = one(s, '\tbool bj3g_inv = false;', f'\tint bj3k = 0;  // {MARK}: 1 = drawn from the record, 2 = being recorded\n\tbool bj3g_inv = false;')
    s = one(s, 'loc_829FEE64:\n', '''loc_829FEE64:
	ctx.r1 = l_r1;
	bj3k = Bejeweled3BallBegin(ctx, base, r29.u32, r22.u32);
	BEJEWELED3_SYNC_IN();
	if (bj3k == 1) goto loc_82A00884;
''')
    s = one(s, 'loc_82A00884:\n', 'loc_82A00884:\n\tif (bj3k == 2) Bejeweled3BallEnd(base, r22.u32);\n')
    s = one(s, 'loc_82A00898:\n', 'loc_82A00898:\n\tif (bj3k == 1) goto loc_82A008A0;  // its colour was not pushed\n')
    s = one(s, 'loc_82A008A0:\n', 'loc_82A008A0:\n\tif (bj3k == 2) Bejeweled3BallDone(base, r22.u32);\n')
    todo[h] = s

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    a = 'void Bj3FlushCensus(uint32_t caller, uint32_t verts) {\n'
    s = one(s, a, f'uint64_t g_bj3_flush_verts = 0;  // {MARK}\n' + a + '  g_bj3_flush_verts += verts;\n')
    s = s.rstrip('\n') + f'\n\n// {MARK}: the menus\' balls, every 4096\nvoid Bj3BallKeepStats(const char* line) {{ REXLOG_INFO("{{}}", line); }}\n'
    todo[g] = s
for p, s in todo.items():
    p.write_text(s)
    print('ball_keep:', p.name)
