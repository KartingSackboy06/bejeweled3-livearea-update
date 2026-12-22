#!/usr/bin/env python3
"""The next level's animated background without a long frame (2026-12-20, NATIVE_REWRITE_PLAN.md). Its animation is loaded in one go on the main thread (0.25 to 0.55 s,
in the middle of the hyperspace); more than half of that the main thread only waits for the game's loader thread, which fetches the animation's pictures.
bg_prefetch_block.cpp asks for them as soon as the background is made, with the game's own call that does not wait (8244E548); for a hyperspace already at its start, together with the still picture.
After apply_vita_quest_start.py. The block is replaced when it changed. Off: nobgprefetch.txt
usage: apply_vita_bg_prefetch.py <tree>"""
import pathlib
import sys

here = pathlib.Path(__file__).parent
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_bg_prefetch.py'


def put(name, anchor, new, decl):
    hits = [p for p in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if f'DEFINE_REX_FUNC({name})' in p.read_text()]
    if len(hits) != 1:
        sys.exit(f'bg_prefetch: {name} found in {len(hits)} files')
    s = hits[0].read_text()
    if decl in s:
        return
    i = s.index(f'DEFINE_REX_FUNC({name})')
    j = s.find(anchor, i)
    if j < 0 or j > s.find('\n}\n', i):
        sys.exit(f'bg_prefetch: {name}: no anchor')
    s = s[:i] + decl + f'  // {MARK}\n' + s[i:j] + new + s[j:]
    hits[0].write_text(s)
    print('bg_prefetch:', name, 'in', hits[0].name)


a = '\tBj3BackgroundWaits(r28.u32);  // apply_vita_quest_start.py\n'
put('sub_82A618D8', a, f'\tBj3BackgroundComes(r28.u32);  // {MARK}\n', 'void Bj3BackgroundComes(uint32_t bg);')
put('sub_82A63150', '\tctx.r11.s64 = 2;\n', f'\tif (!Bj3BackgroundReady(base, r30.u32)) goto loc_82A631C0;  // {MARK}\n', 'bool Bj3BackgroundReady(uint8_t* base, uint32_t bg);')
put('sub_829BC638', '\t// mr r30,r3\n', f'\tBj3HyperspaceState(ctx, base);  // {MARK}\n', 'void Bj3HyperspaceState(PPCContext& ctx, uint8_t* base);')
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = old = g.read_text()
a, z = '// bg prefetch begin\n', '// bg prefetch end\n'
block = a + (here / 'bg_prefetch_block.cpp').read_text() + z
if a in s:
    s = s[:s.index(a)] + block + s[s.index(z) + len(z):]
else:
    q = '// quest start begin\n'
    if s.count(q) != 1:
        sys.exit('bg_prefetch: run apply_vita_quest_start.py first')
    s = s.replace(q, block + q)
call = '  Bj3BackgroundEarly(ctx, base);  // apply_vita_quest_start.py\n'
if 'Bj3BackgroundPrefetch(ctx, base);' not in s[s.index(call) - 80 - len(MARK):s.index(call)]:
    if s.count(call) != 1:
        sys.exit('bg_prefetch: the call before a frame')
    s = s.replace(call, f'  Bj3BackgroundPrefetch(ctx, base);  // {MARK}\n' + call)
    d = 'static void Bj3BackgroundEarly(PPCContext& ctx, uint8_t* base);  // apply_vita_quest_start.py\n'
    if s.count(d) != 1:
        sys.exit('bg_prefetch: declaration')
    s = s.replace(d, f'static void Bj3BackgroundPrefetch(PPCContext& ctx, uint8_t* base);  // {MARK}\n' + d)
a = '  g_bg_waits.bg = 0, pending = 0;\n'
if 'if (!Bj3BackgroundReady(base, bg)) return;' not in s:
    if s.count(a) != 1:
        sys.exit('bg_prefetch: the early load')
    s = s.replace(a, f'  if (!Bj3BackgroundReady(base, bg)) return;  // {MARK}\n' + a)
if s != old:
    g.write_text(s)
    print('bg_prefetch:', g.name)
# a new board (a mode opens): its background is not waited for (bg_prefetch_block.cpp, Bj3BackgroundBoard), from the board's update 82A40A50
h = root / 'generated/hot/n_82A40A50.h'
t = h.read_text()
if MARK not in t:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if t.count(a) != 1 or t.count('#pragma once\n') != 1:
        sys.exit('bg_prefetch: the board update is not in n_82A40A50.h')
    t = t.replace(a, a + f'  Bj3BackgroundBoard(ctx.r3.u32, REX_LOAD_U32(ctx.r3.u32));  // {MARK}\n')
    t = t.replace('#pragma once\n', f'#pragma once\nvoid Bj3BackgroundBoard(uint32_t board, uint32_t type);  // {MARK}\n', 1)
    h.write_text(t)
    print('bg_prefetch:', h.name)
