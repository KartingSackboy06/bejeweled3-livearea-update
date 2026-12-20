#!/usr/bin/env python3
"""Aura effects of the special gems are thinned at birth (fxspawn_block.h; 2026-12-19, NATIVE_REWRITE_PLAN.md).
Off: nofxspawn.txt. After apply_vita_fx_thin.py and apply_vita_fxlist_native.py, before apply_vita_hot_split.py.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/hot'
MARK = 'apply_vita_fx_spawn.py'
here = pathlib.Path(__file__).parent
INC = f'#pragma once\n#include "bj3_fxspawn.h"  // {MARK}\n'
todo = {}


def patch(name, edits):
    p = root / name
    s = p.read_text()
    if MARK in s:
        return
    for a, b in edits + [('#pragma once\n', INC)]:
        if s.count(a) != 1:
            sys.exit(f'fx_spawn: {a[:60]!r} found {s.count(a)} times in {name}')
        s = s.replace(a, b)
    todo[p] = s


patch('n_82993608.h', [
    # the spawn loop: after "index < count"
    ('\tif (!cr6.lt) goto loc_8299415C;\n',
     '\tif (!cr6.lt) goto loc_8299415C;\n'
     f'\tif (bj3fxspawn::Skip()) {{ r15.s64 = r15.s64 + 1; goto loc_82993920; }}  // {MARK}\n'),
    # the effect goes into its list
    ('loc_82994128:\n\tREX_STORE_D_U32(r31.u32, 80, r21.u32);\n',
     'loc_82994128:\n\tREX_STORE_D_U32(r31.u32, 80, r21.u32);\n'
     f'\tif (bj3fxspawn::N()) REX_STORE_D_U32(r21.u32, 444, REX_LOAD_D_U32(r21.u32, 444) | bj3fxspawn::kMade);  // {MARK}\n'),
])
p = root / 'n_829E0E60.h'
s = p.read_text()
if MARK not in s:
    a = 'if (!bj3fxthin::Skip(r20.u32, r31.u32)) '
    if s.count(a) != 2 or s.count('#pragma once\n') != 1:
        sys.exit('fx_spawn: the two thinned draws not found in n_829E0E60.h')
    s = s.replace(a, 'if ((REX_LOAD_D_U32(r31.u32, 444) & bj3fxspawn::kMade) || !bj3fxthin::Skip(r20.u32, r31.u32)) ')
    todo[p] = s.replace('#pragma once\n', INC)
# the native list drawing, wherever apply_vita_fxlist_native.py put it
a = 'if (bj3fxthin::Skip(list, e)) continue;'
hits = [q for q in sorted(root.glob('*.h')) if a in (todo.get(q) or q.read_text())]
if hits:
    q = hits[0]
    s = todo.get(q) or q.read_text()
    s = s.replace(a, f'if (!(REX_LOAD_U32(e + 444) & bj3fxspawn::kMade) && bj3fxthin::Skip(list, e)) continue;  // {MARK}')
    if 'bj3_fxspawn.h' not in s:
        s = s.replace('#pragma once\n', INC, 1)
    todo[q] = s
elif not any('bj3fxspawn::kMade) && bj3fxthin::Skip(list, e)' in q.read_text() for q in root.glob('*.h')):
    sys.exit('fx_spawn: the native list drawing was not found')
dst = root / 'bj3_fxspawn.h'
if not dst.exists() or dst.read_text() != (here / 'fxspawn_block.h').read_text():
    shutil.copyfile(here / 'fxspawn_block.h', dst)
    print('fx_spawn:', dst.name)
for p, s in todo.items():
    p.write_text(s)
    print('fx_spawn:', p.name)
