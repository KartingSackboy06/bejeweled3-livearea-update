#!/usr/bin/env python3
"""The speed bonus text of Lightning, second part (after apply_vita_speed_text.py; 2026-12-20, NATIVE_REWRITE_PLAN.md). Limited to 12 paintings a second it still
took a fifth of the game thread (c32cp: 18 ms each): the flames are a particle effect drawn in software, so are the letters. Now (speedpics_native_block.h):
one second of flames is kept and played in a loop (the effect then needs neither drawing nor updates); the text's picture is kept until its number, colour
or the multiplier changes; the two are mixed with NEON; no flames: that picture is left alone.
Off: ux0:data/bejeweled3/nospeedpics.txt. Check: speedpicscheck.txt. Before apply_vita_hot_split.py. Idempotent."""
import pathlib
import sys

app = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
hot = app / 'generated/hot'
MARK = 'apply_vita_speed_pictures.py'
src = (pathlib.Path(__file__).parent / 'speedpics_native_block.h').read_text()
h = hot / 'bj3_speedpics.h'
if not h.exists() or h.read_text() != src:
    h.write_text(src)
    print('speed pictures:', h.name)


def once(s, old, new, what, lo=0, hi=None):
    part = s[lo:hi]
    if part.count(old) != 1:
        sys.exit(f'speed pictures: {what}: {part.count(old)} places')
    return s[:lo] + part.replace(old, new) + (s[hi:] if hi is not None else '')


NS = '::bejeweled3::speedpics::'
IN = 'BEJEWELED3_SYNC_IN();'
p = hot / 'n_82A1C9B0.h'
s = p.read_text()
if MARK not in s:
    a = s.index('speedtext::Keep(base, r30.u32)')
    b = s.index('\nloc_82A1CCC4:\n', a)
    s = once(s, '\tl_r10.u64 = REX_LOAD_D_U32(r30.u32, 4168);\n\tl_r5.s64 = 0;\n',
             f'\tif ({NS}Flames(ctx, base, r30.u32)) {{ {IN} goto loc_flames_kept; }}  // {MARK}\n\tl_r10.u64 = REX_LOAD_D_U32(r30.u32, 4168);\n\tl_r5.s64 = 0;\n', 'flames', a, b)
    b = s.index('\nloc_82A1CCC4:\n', a)
    s = once(s, '\tl_r3.u64 = REX_LOAD_D_U32(r30.u32, 4164);\n\tl_r6.u64 = REX_LOAD_D_U32(l_r3.u32, 0);\n\tl_r5.u64 = REX_LOAD_D_U32(l_r6.u32, 56);\n',
             f'\t{NS}FlamesDone(ctx, base, r30.u32); {IN}\nloc_flames_kept:\n\tl_r3.u64 = REX_LOAD_D_U32(r30.u32, 4164);\n\tl_r6.u64 = REX_LOAD_D_U32(l_r3.u32, 0);\n'
             '\tl_r5.u64 = REX_LOAD_D_U32(l_r6.u32, 56);\n', 'flames done', a, b)
    b = s.index('\nloc_82A1CCC4:\n', a)
    s = once(s, '\tl_r4.s64 = r27.s64 + -200;\n',
             f'\tif ({NS}Text(ctx, base, r30.u32)) {{ {IN} if (int32_t(REX_LOAD_U32(r30.u32 + 4136)) > 0) goto loc_82A1CF90; goto loc_82A1D0CC; }}\n\t{IN}\n'
             '\tl_r4.s64 = r27.s64 + -200;\n', 'text', a, b)
    s = once(s, '\nloc_82A1CF90:\n', f'\nloc_82A1CF90:\n\t{NS}TextDone(ctx, base, r30.u32); {IN}\n', 'text done')
    s = once(s, '\nloc_82A1D040:\n', f'\nloc_82A1D040:\n\tconst uint32_t speed_text = l_r3.u32;\n\tif ({NS}Mix(base, r30.u32, speed_text, r29.u32, l_r5.s32)) goto loc_82A1D0CC;\n', 'mix')
    c = s.index('\nloc_82A1D0BC:\n')
    s = once(s, '\tREX_LOOP_OUT(ll_r11, l_r11);\nloc_82A1D0CC:\n', f'\tREX_LOOP_OUT(ll_r11, l_r11);\n\t{NS}MixDone(base, speed_text);\nloc_82A1D0CC:\n', 'mix done', c)
    s = s.replace('\tconst uint32_t speed_text = l_r3.u32;\n', '\tspeed_text = l_r3.u32;\n', 1)
    s = once(s, 'inline void Native(PPCContext& ctx, uint8_t* base) {\n', 'inline void Native(PPCContext& ctx, uint8_t* base) {\n  uint32_t speed_text = 0;\n', 'start')
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_speedpics.h"  // {MARK}\n', 1)
    p.write_text(s)
    print('speed pictures:', p.name)
p = hot / 'n_82A40A50.h'
s = p.read_text()
if MARK not in s:
    s = once(s, '\tif (!cr6.gt) goto loc_82A41208;\n', f'\tif (!cr6.gt || {NS}Complete()) goto loc_82A41208;  // {MARK}\n', 'update')
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_speedpics.h"  // {MARK}\n', 1)
    p.write_text(s)
    print('speed pictures:', p.name)
g = app / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
if MARK not in t:
    g.write_text(t.rstrip('\n') + f'''

// {MARK}
void Bj3SpeedPicsLog(const char* what, int a, int b, int c, int d) {{ REXLOG_INFO("[speedpics] {{}} {{}} {{}} {{}} {{}}", what, a, b, c, d); }}
''')
    print('speed pictures:', g.name)
