#!/usr/bin/env python3
"""Kept pictures without saving and loading the frame around them (pictures_block.cpp; 2026-12-20, NATIVE_REWRITE_PLAN.md). Also copies the newest
quest_backdrop_block.cpp. After apply_vita_quest.py, apply_vita_draw_up.py and apply_vita_dialog_cache.py; then run apply_vita_layers.py. Idempotent."""
import pathlib
import sys

here = pathlib.Path(__file__).parent
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_pictures.py'


def edit(p, *pairs):
    s = p.read_text()
    if MARK in s:
        return
    for a, b in pairs:
        if s.count(a) != 1:
            sys.exit(f'pictures: {s.count(a)} x {a[:70]!r} in {p.name}')
        s = s.replace(a, b)
    p.write_text(s)
    print('pictures:', p.name)


edit(root / 'src/renut_engine/gpu/d3d/d3d_native_state.cpp',
     ('  if (v == 0x10001u) return v;                                // no blending',
      f'  if (g_layer_blend == 6) return (v & 0xFFFFu) | 0x01000000u; // {MARK}: a solid picture keeps its alpha\n'
      '  if (v == 0x10001u) return v;                                // no blending'))
edit(root / 'generated/hot/bj3_drawup.h',
     ('namespace bejeweled3::drawup {', f'extern uint32_t g_bj3_draw_ups;  // {MARK}\nnamespace bejeweled3::drawup {{'),
     ('inline bool Draw(PPCContext& ctx, uint8_t* base) {\n', 'inline bool Draw(PPCContext& ctx, uint8_t* base) {\n  ++g_bj3_draw_ups;\n'))
edit(root / 'generated/hot/n_823FBC48.h',
     ('#pragma once\n', f'#pragma once\nvoid Bj3FrameStart(PPCContext& ctx, uint8_t* base, uint32_t image);  // {MARK}\n'),
     ('loc_823FBCD0:\n', f'loc_823FBCD0:\n\t{{ const PPCContext was = ctx; ctx.r1 = l_r1; Bj3FrameStart(ctx, base, REX_LOAD_D_U32(r30.u32, 92)); ctx = was; }}  // {MARK}\n'))
# the board's picture: no overlay request while it is made before the frame
head = 'DEFINE_REX_FUNC(sub_82A14078) {'
p = next(f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if head in f.read_text())
s = p.read_text()
if MARK not in s:
    i = s.index(head)
    j = s.index('\n}\n', i)
    body = s[i:j]
    call = '\t__imp__sub_823FC458(ctx, base);\n'
    if body.count(call) != 1:
        sys.exit('pictures: overlay request')
    s = s[:i] + body.replace(call, f'\tif (!g_bj3_no_overlay) __imp__sub_823FC458(ctx, base);  // {MARK}\n') + s[j:]
    s = s.replace('\n', f'\nextern bool g_bj3_no_overlay;  // {MARK}\n', 1)
    p.write_text(s)
    print('pictures:', p.name)

g = root / 'src/bejeweled3_frame_hooks.cpp'
t = old = g.read_text()


def put(t, name, block, before=None):
    a, z = f'// {name} begin\n', f'// {name} end\n'
    if a in t:
        i, j = t.index(a), t.index(z) + len(z)
        return t[:i] + a + block + z + t[j:]
    if t.count(before) != 1:
        sys.exit(f'pictures: {before[:60]!r}')
    return t.replace(before, a + block + z + before)


first = next(l for l in t.split('\n') if l.startswith('void Bejeweled3BgSolid(') and l.rstrip().endswith('apply_vita_quest.py')) + '\n'
t = put(t, 'pictures', (here / 'pictures_block.cpp').read_text(), first)
t = put(t, 'quest_backdrop', (here / 'quest_backdrop_block.cpp').read_text())
solid = '    Bejeweled3BgSolid(ctx, base, gl, fr1 + 100, cur);  // apply_vita_quest.py\n'
if solid in t:
    t = t.replace(solid, f'    Bejeweled3BgSolid(ctx, base, gl, fr1 + 100, 0);  // {MARK}\n')
    a = '    ctx.r3.u64 = gl; ctx.r4.u64 = cur; sub_8240F390(ctx, base);           // Graphics on the picture\n'
    b = '    ctx.r3.u64 = gl; ctx.r4.u64 = 0; sub_82409BD0(ctx, base);\n'
    if t.count(a) != 1 or t.count(b) != 1:
        sys.exit('pictures: background refresh')
    t = t.replace(a, f'    Bj3PictureFresh(base, BgLoad32(base, uint32_t(r4) + 112), cur);  // {MARK}\n' + a)
    t = t.replace(b, b + f'    Bejeweled3BgSolid(ctx, base, gl, fr1 + 100, cur);  // {MARK}\n')
if t != old:
    g.write_text(t)
    print('pictures:', g.name)
