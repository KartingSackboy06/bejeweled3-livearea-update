#!/usr/bin/env python3
"""Ice Storm: a column breaks with the game's own lighter animation ("crush2D", used when 823FE350 says there is no 3D): 27-37 fps instead of 15-20 (2026-12-20,
NATIVE_REWRITE_PLAN.md). Off: ux0:data/bejeweled3/icecrush3d.txt. Was a part of apply_vita_ice_test. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
NOTE = '// the ice_light patch'
p = next(f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_829B12D0) {' in f.read_text())
s = p.read_text()
if 'Bj3IceLight' not in s:
    i = s.index('DEFINE_REX_FUNC(sub_829B12D0) {')
    j = s.index('\n}\n', i)
    call = '\tREX_INL(sub_823FE350)(ctx, base);\n'
    if s[i:j].count(call) != 4:
        sys.exit(f'ice light: {s[i:j].count(call)} calls')
    s = s[:i] + s[i:j].replace(call, call + f'\tBj3IceLight(ctx);  {NOTE}\n') + s[j:]
    s = s.replace('\n', f'\nvoid Bj3IceLight(PPCContext& ctx);  {NOTE}\n', 1)
    p.write_text(s)
    print('ice light:', p.name)
g = root / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
if 'void Bj3IceLight(' not in t:
    g.write_text(t.rstrip('\n') + f'''

{NOTE}
void Bj3IceLight(PPCContext& ctx) {{
  static const bool full = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/icecrush3d.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
  if (!full) ctx.r3.u64 = 0;
}}
''')
    print('ice light:', g.name)
