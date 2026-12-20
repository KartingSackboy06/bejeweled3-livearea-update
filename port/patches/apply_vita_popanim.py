#!/usr/bin/env python3
"""The animation player's drawing, native (2026-12-20, NATIVE_REWRITE_PLAN.md): popanim_native_block.h replaces sub_82425EB8 (interface frames, ice columns, the
mine's frame, butterflies' backgrounds ...) with the plain case of sub_82424C18 and the matrix helpers; listeners, effects and pictures stay calls.
Off: ux0:data/bejeweled3/nopopanim.txt. Check: popanimcheck.txt (every draw compared with the game's). Before apply_vita_hot_split.py. Idempotent."""
import pathlib
import sys

app = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
hot = app / 'generated/hot'
MARK = 'apply_vita_popanim.py'
src = (pathlib.Path(__file__).parent / 'popanim_native_block.h').read_text()
h = hot / 'bj3_popanim.h'
if not h.exists() or h.read_text() != src:
    h.write_text(src)
    print('popanim:', h.name)
p = hot / 'n_82425EB8.h'
s = p.read_text()
if MARK not in s:
    head = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(head) != 1:
        sys.exit('popanim: head')
    s = s.replace(head, head + f'  ::bejeweled3::popanim::Check popanim_check(ctx, base);  // {MARK}\n  if (!::bejeweled3::popanim::kCheck && ::bejeweled3::popanim::Draw(ctx, base)) return;\n')
    for call, kind, rect in (('sub_8240BBA0(ctx, base);', 1, 'ctx.r7.u32'), ('sub_8240C370(ctx, base);', 2, 'ctx.r7.u32'), ('sub_8240C508(ctx, base);', 3, 'ctx.r6.u32'),
                             ('__imp__sub_8240DBC0(ctx, base);', 4, 'ctx.r8.u32')):
        old = ' while (0); ' + call
        if s.count(old) != 1:
            sys.exit(f'popanim: {call} {s.count(old)} times')
        s = s.replace(old, f' while (0); ::bejeweled3::popanim::Seen(ctx, base, {kind}, {rect}); ' + call)
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_popanim.h"  // {MARK}\n', 1)
    p.write_text(s)
    print('popanim:', p.name)
g = app / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
if MARK not in t:
    g.write_text(t.rstrip('\n') + f'''

// {MARK}: check mode report
void Bj3PopAnimLog(uint32_t draws, uint32_t bad, int kind, uint32_t img, const float* want, const float* got) {{
  if (kind < 0) REXLOG_INFO("[popanimcheck] {{}} draws, {{}} wrong", draws, bad);
  else if (!want) REXLOG_INFO("[popanimcheck] WRONG #{{}}: {{}} draws noted, the game stopped earlier", bad, img);
  else REXLOG_INFO("[popanimcheck] WRONG #{{}} kind {{}} picture {{:X}}: game {{}} {{}} {{}}, here {{}} {{}} {{}}", bad, kind, img, want[0], want[1], want[2], got[0], got[1], got[2]);
}}
''')
    print('popanim:', g.name)
