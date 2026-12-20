#!/usr/bin/env python3
"""The glass mesh of the menus' crystal balls from tables (ball_mesh_block.cpp; 2026-12-19, NATIVE_REWRITE_PLAN.md). After
apply_vita_menu_grid.py. Off: noballmesh.txt; check: ballcheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_ball_mesh.py'
here = pathlib.Path(__file__).parent
todo = {}


def one(s, a, b):
    if s.count(a) != 1:
        sys.exit(f'ball_mesh: {a!r} found {s.count(a)} times')
    return s.replace(a, b)


h = root / 'generated/hot/n_829FEE20.h'
s = h.read_text()
if MARK not in s:
    s = one(s, '\tbool bj3g_inv = false;', f'\tconst int bj3m = Bejeweled3BallMode();  // {MARK}: 1 = the native mesh\n\tdouble bj3m_zoom = 0.0;\n\tbool bj3g_inv = false;')
    s = one(s, '\tr28.u64 = r17.u64;\nloc_829FF4A8:\n', f'''\tif (bj3m) {{  // {MARK}
		ctx.r3.u64 = r16.u64;
		sub_82420BD8(ctx, base);
		bj3m_zoom = ctx.f1.f64;
		BEJEWELED3_SYNC_IN();
		if (bj3m == 1) goto bj3m_gate;
	}}
	r28.u64 = r17.u64;
loc_829FF4A8:
''')
    s = one(s, '\tr24.s64 = r29.s64 + 328;\n', 'bj3m_gate:\n\tr24.s64 = r29.s64 + 328;\n')
    s = one(s, 'loc_829FF690:\n', '\tif (bj3m == 1) goto bj3m_width;\nloc_829FF690:\n')
    s = one(s, '\tif (ctr.u32 != 0) goto loc_829FF690;\n', '\tif (ctr.u32 != 0) goto loc_829FF690;\nbj3m_width:\n')
    mesh = ('Bejeweled3BallMesh(base, r29.u32, r22.u32, bj3m_zoom, f23.f64, f24.f64, bj3g_f25, bj3g_f26, '
            'bj3g_f27, bj3g_f30, bj3g_f31);')
    s = one(s, 'bj3g_vertex:\n', f'\tif (bj3m == 1) goto bj3m_strips;\nbj3g_vertex:\n')
    s = one(s, '\tl_r11.s64 = -2004353024;\n', f'bj3m_strips:\n\tif (bj3m) {mesh}\n\telse Bejeweled3BallLearn(base, r29.u32);\n\tl_r11.s64 = -2004353024;\n')
    s = one(s, 'loc_829FFAC8:\n', 'loc_829FFAC8:\n\tif (bj3m == 1) { Bejeweled3BallStrip(base, r27.u32, r31.u32 + 864); goto bj3m_draw; }\n')
    i = s.index('\tif (ctr.u32 != 0) goto loc_829FFB34;\n')
    a = '\tcr6.compare<uint32_t>(r20.u32, 0, xer);\n'
    j = s.index(a, i)
    s = s[:j] + '\tif (bj3m == 2) Bejeweled3BallCompare(base, r27.u32, r31.u32 + 864);\nbj3m_draw:\n' + s[j:]
    first = '#pragma once\n' if '#pragma once\n' in s else None
    decl = f'''int Bejeweled3BallMode();  // {MARK}
void Bejeweled3BallLearn(uint8_t* base, uint32_t widget);
void Bejeweled3BallMesh(uint8_t* base, uint32_t widget, uint32_t g, double zoom, double size, double shift, uint64_t u0, uint64_t half_h, uint64_t half_w, uint64_t fy, uint64_t fx);  // doubles, as bits
void Bejeweled3BallStrip(uint8_t* base, uint32_t ring, uint32_t to);
void Bejeweled3BallCompare(uint8_t* base, uint32_t ring, uint32_t at);
'''
    todo[h] = one(s, first, first + decl) if first else decl + s
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s.rstrip('\n') + '\n' + (here / 'ball_mesh_block.cpp').read_text()
for p, s in todo.items():
    p.write_text(s)
    print('ball_mesh:', p.name)
