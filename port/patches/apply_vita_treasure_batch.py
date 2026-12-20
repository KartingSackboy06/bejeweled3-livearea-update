#!/usr/bin/env python3
"""Buried Treasure's ground in batches (2026-12-20). sub_829C0568 draws the ground in passes; for every
cell it switches to "write the mask", draws the cell's mask, switches to "draw inside the mask" and draws the cell: three state changes a cell, nothing can be
put together. Now a pass draws all its masks, switches once, then draws all its cells. Each cell is still cut to its own square.

Second part: fully dug cells were drawn four times. Pass 3 draws them with alpha 0; what pass 1 draws of them, pass 4 draws again over everything between, with the
same mask, picture and place: both left out. Of pass 0 (the dark edge, 1 pixel off) only the cells with a neighbour that is not dug can be seen.
usage: apply_vita_treasure_batch.py <tree>"""
import pathlib
import re
import sys

tree = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_treasure_batch.py'
p = next((f for f in sorted((tree / 'app/generated/default').glob('*_recomp.*.cpp')) if re.search(r'\bsub_829C0568\) \{', f.read_text())), None)
if not p:
    sys.exit('treasure_batch: sub_829C0568 not found')
s = p.read_text()
a = re.search(r'^.*\bsub_829C0568\) \{\n', s, re.M)
e = s.index('\n}\n', a.end())
head, f, tail = s[:a.end()], s[a.end():e], s[e:]
PASSES = '// ' + MARK + ': passes'


def once(f, old, new, what):
    if f.count(old) != 1:
        sys.exit(f'treasure_batch: {what}: {f.count(old)} places')
    return f.replace(old, new)


def passes(f):
    f = '\tuint8_t bj3_dug[10][10] = {};  ' + PASSES + '\n' + f
    at = '\tgoto loc_829C074C;\nloc_829C0748:\n'
    f = once(f, at, '''\tfor (uint32_t x = 0; x < 8; ++x)  // which cells are fully dug (1.0)
		for (uint32_t y = 0; y < 8; ++y) {
			ctx.r3.u64 = r14.u32 + 280 + x * 128 + y * 1024;
			ctx.lr = 0x829C07A4;
			__imp__sub_82420BD8(ctx, base);
			bj3_dug[y + 1][x + 1] = ctx.f1.f64 == 1.0;
		}
	ctx.fpscr.disableFlushMode();
	ctx.r4.u64 = r21.u64;
''' + at, 'dug')
    return once(f, 'loc_829C07E0:\n', '''loc_829C07E0:
	if (r21.s32 == 1 || r21.s32 == 3) goto loc_829C0A74;
	if (r21.s32 == 0) {
		int around = 0;
		for (int y = 0; y < 3; ++y) for (int x = 0; x < 3; ++x) around += bj3_dug[r24.s32 + y][r25.s32 + x];
		if (around == 9) goto loc_829C0A74;
	}
''', 'skip')


if MARK in f:
    if PASSES not in f:
        p.write_text(head + passes(f) + tail)
        print('treasure_batch: passes,', p.name)
    sys.exit(0)


f = '\tint bj3_phase = 0;  // ' + MARK + ': 1 = the masks of the pass, 2 = its cells, 0 = as the game does\n\tbool bj3_first = false;\n' + f
f = once(f, 'loc_829C0B0C:\n', '''\t{  // passes 0, 1, 3, 4 with the mask helper (+80), more than one cell
		const uint32_t pass = REX_LOAD_D_U32(r31.u32, 88);
		bj3_phase = REX_LOAD_D_U32(r31.u32, 80) && pass != 2 && pass != 5 && r21.s32 > 1;
		bj3_first = true;
	}
loc_829C0B0C:
''', 'loop')
call = '__imp__sub_8240A6B8(ctx, base);\n'
for lr_mode, lr_mask, skip, done in (('829C0ED4', '829C0F38', 'loc_829C0F50', 'goto loc_829C141C;'), ('829C1004', '829C1068', 'loc_829C1080', 'goto loc_829C141C;'),
                                     ('829C1310', '829C1374', 'loc_829C1390', '{ if (!REX_LOAD_D_U32(r31.u32, 88)) goto loc_829C1440; goto loc_829C141C; }')):
    f = once(f, f'\tif (cr6.eq) goto {skip};\n', f'\tif (cr6.eq) goto {skip};\n\tif (bj3_phase == 2) goto {skip};\n', skip)
    f = once(f, f'\tctx.lr = 0x{lr_mode};\n\t{call}', f'\tctx.lr = 0x{lr_mode};\n\tif (bj3_phase != 1 || bj3_first) {call}\tbj3_first = false;\n', lr_mode)
    m = f'\tctx.lr = 0x{lr_mask};\n\t__imp__sub_8294FF10(ctx, base);\n'
    f = once(f, m, m + f'\tif (bj3_phase == 1) {done}\n', lr_mask)
f = once(f, '\tif (!cr0.eq) goto loc_829C0B0C;\n', '''\tif (!cr0.eq) goto loc_829C0B0C;
	if (bj3_phase == 1) {  // all masks drawn: now the cells
		bj3_phase = 2;
		r23.u64 = r20.u64;
		r21.s64 = int32_t(r18.u32 - r20.u32) >> 3;
		ctx.r5.s64 = 0, ctx.r4.s64 = 3, ctx.r3.u64 = REX_LOAD_D_U32(r31.u32, 80);
		ctx.f2.f64 = f29.f64, ctx.f1.f64 = f27.f64;
		ctx.lr = 0x829C138C;
		''' + call + '''		goto loc_829C0B0C;
	}
''', 'end')
p.write_text(head + passes(f) + tail)
print('treasure_batch:', p.name)
