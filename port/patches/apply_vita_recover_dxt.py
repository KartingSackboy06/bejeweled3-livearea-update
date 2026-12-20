#!/usr/bin/env python3
"""Pixels read back from DXT5 textures (recover_dxt_block.cpp, 2026-12-20). After apply_vita_layers.py. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_recover_dxt.py'
g = root / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
a, z = '// recover dxt begin\n', '// recover dxt end\n'
if a in t:
    t = t[:t.index(a)] + t[t.index(z) + len(z):]
new = t.rstrip('\n') + '\n\n' + a + (pathlib.Path(__file__).parent / 'recover_dxt_block.cpp').read_text() + z
if new != g.read_text():
    g.write_text(new)
    print('recover_dxt:', g.name)
head = 'DEFINE_REX_FUNC(sub_82560360) {\n\tREX_FUNC_PROLOGUE();\n'
f = next((f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if head in f.read_text()), None)
if f is None:
    sys.exit('recover_dxt: 82560360 not found')
s = f.read_text()
if MARK not in s:
    s = s.replace(head, head + f'\tif (Bj3RecoverDxt(ctx, base)) return;  // {MARK}\n')
    s = s.replace('\n', f'\nbool Bj3RecoverDxt(PPCContext& ctx, uint8_t* base);  // {MARK}\n', 1)
    f.write_text(s)
    print('recover_dxt:', f.name)
