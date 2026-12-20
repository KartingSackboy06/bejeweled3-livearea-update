#!/usr/bin/env python3
"""Native Sexy Transform rotation (2026-12-18, NATIVE_GFX_PLAN.md status log).

Draw-side matrix math only: Transform::RotateRad (sub_8243AF58), Transform::MakeComplex (sub_8243AE38) and
SexyTransform2D::RotateRad (sub_822E00F0: rotation matrix from the CRT sin/cos sub_825DD678/sub_825DD758, product
sub_822DFF80, copy sub_8243ACF8). The board effects' rotated sprites (flame-gem auras, ~300 a frame) went through
these at ~11 us each (c22x5). Same fields, same stores; host sin/cos and unfused multiply-adds (visual only).
The recompiled bodies run when ux0:data/bejeweled3/noxf.txt exists (checked once).
Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_transform_native.py'
here = pathlib.Path(__file__).parent
shutil.copyfile(here / 'transform_native_block.h', root / 'generated/default/bj3_transform_native.h')

for addr, hook in (('8243AF58', 'Bj3XfRotate'), ('8243AE38', 'Bj3XfMakeComplex'), ('822E00F0', 'Bj3XfRotate2D')):
    hits = [p for p in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp')
            if f'DEFINE_REX_FUNC(sub_{addr})' in p.read_text()]
    if len(hits) != 1: sys.exit(f'transform_native: sub_{addr} found in {len(hits)} files')
    f = hits[0]; s = f.read_text()
    if f'{hook}(ctx, base)) return;  // {MARK}' in s: continue
    a = f'DEFINE_REX_FUNC(sub_{addr}) {{\n\tREX_FUNC_PROLOGUE();\n'
    if s.count(a) != 1: sys.exit(f'transform_native: sub_{addr} entry not found once')
    s = s.replace(a, a + f'\tif ({hook}(ctx, base)) return;  // {MARK}\n', 1)
    first = s.index('\n') + 1
    if 'bj3_transform_native.h' not in s:
        s = s[:first] + f'#include "bj3_transform_native.h"  // {MARK}\n' + s[first:]
    f.write_text(s); print('transform_native:', addr, 'in', f.name)
