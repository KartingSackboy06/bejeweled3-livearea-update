#!/usr/bin/env python3
"""Leaderboards: no "SHOW GAMER CARD" button on the Vita (the Xbox gamer card UI is a stub; the button did nothing).

The leaderboard dialog makes the button (dialog button 9998, its label string 734) and then moves it with a virtual
call (vtable +164, x in r4, y in r5). This puts it far below the screen instead: its glyph is not drawn on screen,
and the touch prompts never see it. Pressing Cross on the board still reaches the (empty) gamer card call.

Edits the generated code (app/generated: derived from the game, local only), so it runs after codegen. Idempotent.
    python3 apply_vita_no_gamercard.py <bj3vita tree>
"""
import pathlib
import sys

MARK = '/* [vita] no gamer card button */'
MOVE = '\tctx.r4.u64 = ctx.r4.u64 - ctx.r6.u64;\n'
LABEL = '\t// li r5,734\n'


def main():
    root = pathlib.Path(sys.argv[1]) / 'app' / 'generated' / 'default'
    hits = 0
    for f in sorted(root.glob('*.cpp')):
        s = f.read_text()
        if LABEL not in s:
            continue
        if MARK in s:
            print(f'{f.name}: already patched')
            return
        at = s.find(LABEL)
        while at >= 0:
            # the button's move call comes just before its label: the last "subf r4,r6,r4" within 60 lines above
            window = s.rfind('\n', 0, max(0, at - 6000))
            move = s.rfind(MOVE, window if window > 0 else 0, at)
            if move >= 0 and '// li r4,9998' in s[max(0, move - 3000):move]:
                end = move + len(MOVE)
                s = s[:end] + f'\tctx.r5.s64 = 20000;  {MARK}\n' + s[end:]
                hits += 1
                f.write_text(s)
                print(f'{f.name}: patched')
                break
            at = s.find(LABEL, at + 1)
    if hits != 1:
        sys.exit(f'expected one gamer card button, patched {hits}')


if __name__ == '__main__':
    main()
