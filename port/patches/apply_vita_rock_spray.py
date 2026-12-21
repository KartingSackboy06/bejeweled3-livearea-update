#!/usr/bin/env python3
"""Diamond Mine: fewer rock and gravel pieces when a block breaks (rockfx_native_block.h; 2026-12-21,
NATIVE_REWRITE_PLAN.md). Only one piece in 8 is made; for the others the game's own two random calls are made (same random numbers).
Switches: rockfx.txt (keep one in N; 0 none), norockfx.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_rock_spray.py'
here = pathlib.Path(__file__).parent
hot = root / 'generated/hot'
todo = {}

dst = hot / 'bj3_rockfx_native.h'
if not dst.exists() or dst.read_text() != (here / 'rockfx_native_block.h').read_text():
    shutil.copyfile(here / 'rockfx_native_block.h', dst)
    print('rock_spray:', dst.name)

if (hot / 'n_829E7E20.h').exists():
    sys.exit('rock_spray: sub_829E7E20 has a hot copy now; hook that one instead')
p = next(f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_829E7E20)' in f.read_text())
s = p.read_text()
if MARK not in s:
    a = 'DEFINE_REX_FUNC(sub_829E7E20) {\n\tREX_FUNC_PROLOGUE();\n'
    if s.count(a) != 1:
        sys.exit('rock_spray: sub_829E7E20 not found once')
    s = s.replace(a, a + f'\tif (::bejeweled3::rockfx::Hook(ctx, base)) return;  // {MARK}\n')
    todo[p] = s.replace('\n', f'\n#include "../hot/bj3_rockfx_native.h"  // {MARK}\n', 1)

for p, s in todo.items():
    p.write_text(s)
    print('rock_spray:', p.name)
