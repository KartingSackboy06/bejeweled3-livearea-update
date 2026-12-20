#!/usr/bin/env python3
"""Diamond Mine while its ground moves down (the drill): the particle effects step 12 times a second instead of 25, as in Ice Storm (2026-12-20, user: the drill-down
animation is jarring). The mine's background draw (sub_829E6F10) stores how far the ground has moved (+708). After apply_vita_ice_steps.py.
Bj3MineAt and Bj3MineMoves are in layers_block.cpp. Idempotent."""
import pathlib
import sys

tree = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_mine_scroll.py'
p = tree / 'app/src/bejeweled3_frame_hooks.cpp'
s = p.read_text()
if MARK not in s:
    for a, b in ((' * (Bj3IceStorm() ? 2u : g_fx_turn_slower)', f' * (Bj3IceStorm() || Bj3MineMoves() ? 2u : g_fx_turn_slower)'),
                 ('bool Bj3IceStorm();  // apply_vita_ice_steps.py\n', f'bool Bj3IceStorm();  // apply_vita_ice_steps.py\nbool Bj3MineMoves();  // {MARK}\n')):
        if s.count(a) != 1:
            sys.exit(f'mine_scroll: {s.count(a)} x {a!r}')
        s = s.replace(a, b)
    p.write_text(s)
f = next(f for f in sorted((tree / 'app/generated/default').glob('*_recomp.*.cpp')) if 'DEFINE_REX_FUNC(sub_829E6F10)' in f.read_text())
s = f.read_text()
if MARK not in s:
    i = s.index('DEFINE_REX_FUNC(sub_829E6F10)')
    a = '\tREX_STORE_D_U32(r24.u32, 708, temp.u32);\n'
    j = s.index(a, i) + len(a)
    s = s[:i] + f'void Bj3MineAt(float at);  // {MARK}\n' + s[i:j] + f'\tBj3MineAt(temp.f32);  // {MARK}\n' + s[j:]
    f.write_text(s)
print('mine_scroll:', f.name)
