#!/usr/bin/env python3
"""The game's random number (sub_824210B0: a Mersenne Twister at 0x82B4EE70, 31 bits) without the three nested calls (2026-12-19). Same numbers in the same
order; only the refill every 624 numbers still goes through the game's function. Particles and bolts ask for tens of thousands a second. Idempotent."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/default'
MARK = 'apply_random_native.py'
for p in sorted(root.glob('bejeweled3_recomp.*.cpp')):
    s = p.read_text()
    a = 'DEFINE_REX_FUNC(sub_824210B0) {\n\tREX_FUNC_PROLOGUE();\n'
    if a not in s:
        continue
    if MARK not in s:
        s = s.replace(a, a + f'''\t{{  // {MARK}
\t\tconstexpr uint32_t kState = 0x82B4EE70u;
\t\tconst uint32_t at = REX_LOAD_U32(kState + 2496);
\t\tif (at < 624) {{
\t\t\tuint32_t y = REX_LOAD_U32(kState + 4 * at);
\t\t\tREX_STORE_U32(kState + 2496, at + 1);
\t\t\ty ^= y >> 11;
\t\t\ty ^= (y << 7) & 0x9D2C5680u;
\t\t\ty ^= (y << 15) & 0xEFC60000u;
\t\t\ty ^= y >> 18;
\t\t\tctx.r3.u64 = y & 0x7FFFFFFFu;
\t\t\treturn;
\t\t}}
\t}}
''', 1)
        p.write_text(s)
        print('random:', p.name)
    break
else:
    sys.exit('random: sub_824210B0 not found')
