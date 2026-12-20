#!/usr/bin/env python3
"""Every particle effect at the gems' update rate (2026-12-19, NATIVE_REWRITE_PLAN.md). apply_vita_effect_turn.py gave the gems' effects every 4th update with a
step four times as long (FxEffectUpdateOwn); this gives it to all other places that update one: effects inside animations (8242DE88: backgrounds, ice
columns), the board's own (82A40A50), all modes' extras. Off: ux0:data/bejeweled3/noeffectall.txt (noeffectturn.txt turns all of it off).
After apply_vita_quest.py and every patch that writes n_*.h natives. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_effect_all.py'
CALL = 'sub_82467838(ctx, base);'
DECL = f'void Bj3EffectUpdateAny(PPCContext& ctx, uint8_t* base);  // {MARK}\n'
gen = root / 'generated'
for p in sorted(gen.glob('default/bejeweled3_recomp.*.cpp')) + sorted(gen.glob('hot/n_*.h')):
    s = p.read_text()
    if p.name == 'n_82467838.h' or CALL not in s:
        continue
    n = 0
    out = []
    for line in s.split('\n'):
        if CALL in line and '__imp__' + CALL not in line and 'DEFINE_REX' not in line and 'Bj3EffectUpdateAny' not in line:
            line = line.replace(CALL, 'Bj3EffectUpdateAny(ctx, base);')
            n += 1
        out.append(line)
    if not n:
        continue
    s = '\n'.join(out)
    if DECL not in s:
        a = '#pragma once\n' if p.suffix == '.h' else '\n'
        s = s.replace(a, a + DECL, 1)
    p.write_text(s)
    print('effect_all:', p.name, n)
h = root / 'src/bejeweled3_frame_hooks.cpp'
s = h.read_text()
if MARK not in s:
    h.write_text(s.rstrip('\n') + f'''

// {MARK}
void Bj3EffectUpdateAny(PPCContext& ctx, uint8_t* base) {{
  static const bool off = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/noeffectall.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
  if (off || !ctx.r3.u32) sub_82467838(ctx, base); else FxEffectUpdateOwn(ctx, base);
}}
''')
    print('effect_all:', h.name)
