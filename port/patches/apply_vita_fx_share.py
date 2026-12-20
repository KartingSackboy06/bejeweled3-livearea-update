#!/usr/bin/env python3
"""Recorded glows for hypercubes, star and time gems, and the star's cross (fx_share_block.cpp; 2026-12-19, NATIVE_REWRITE_PLAN.md). After
apply_vita_effect_turn.py and apply_vita_fx_bake.py. Off: nofxshare.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fx_share.py'
here = pathlib.Path(__file__).parent
todo = {}


def one(s, a, b):
    if s.count(a) != 1:
        sys.exit(f'fx_share: {a!r} found {s.count(a)} times')
    return s.replace(a, b)


g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if f'{MARK}: hook' not in s:  # apply_vita_flame_loop.py puts its own note in front
    s = one(s, '  Bejeweled3FxBakeFrame(ctx, base);', f'  Bejeweled3FxBakeFrame(ctx, base); Bejeweled3FxShareFrame(ctx, base);  // {MARK}: hook\n ')
    s = one(s, 'void Bejeweled3FxBakeFrame(PPCContext& ctx, uint8_t* base);\n',
            'void Bejeweled3FxBakeFrame(PPCContext& ctx, uint8_t* base);\nvoid Bejeweled3FxShareFrame(PPCContext& ctx, uint8_t* base);\n')
    s = one(s, 'void Bejeweled3FxDraw(PPCContext& ctx, uint8_t* base) {\n',
            'bool Bj3FxShareDraw(PPCContext& ctx, uint8_t* base, uint32_t fx, uint32_t def, uint32_t g);\nvoid Bejeweled3FxDraw(PPCContext& ctx, uint8_t* base) {\n')
    s = one(s, '  if (kFxBakeCfg[cfg].live_mask == ~0u) {\n',
            f'  if (kFxBakeCfg[cfg].live_mask == ~0u) {{\n    if (Bj3FxShareDraw(ctx, base, live, def, g)) return;  // {MARK}\n')
    s = one(s, 'void Bejeweled3EffectUpdate(PPCContext& ctx, uint8_t* base) {\n', 'static void FxEffectUpdateOwn(PPCContext& ctx, uint8_t* base) {\n')
    s = s.rstrip('\n') + '\n' + (here / 'fx_share_block.cpp').read_text()
    todo[g] = s
h = root / 'generated/hot/n_829D8660.h'
s = h.read_text()
if MARK not in s:
    s = one(s, 'void Bejeweled3EffectUpdate(PPCContext& ctx, uint8_t* base);', f'void Bejeweled3EffectUpdate(PPCContext& ctx, uint8_t* base, uint32_t object);  // {MARK}')
    todo[h] = one(s, ' Bejeweled3EffectUpdate(ctx, base);', ' Bejeweled3EffectUpdate(ctx, base, r31.u32);')
# The crystal balls of the menus.
s = todo.get(g) or g.read_text()
if f'// {MARK}: balls' not in s:
    todo[g] = one(s, "  if (cfg < 0) {\n    uint32_t scale = 128;\n", f"  if (cfg < 0) {{\n    if (Bj3FxShareDraw(ctx, base, live, def, g)) return;  // {MARK}: balls\n    uint32_t scale = 128;\n")
head = '\nDEFINE_REX_FUNC(sub_829FE298) {\n'
hits = [q for q in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')) if head in q.read_text()]
if len(hits) != 1:
    sys.exit('fx_share: sub_829FE298 not found once')
s = hits[0].read_text()
if MARK not in s:
    i = s.index(head)
    j = s.index('\n}\n', i)
    body = s[i:j]
    if body.count('\tsub_82467838(ctx, base);\n') != 2:
        sys.exit('fx_share: 829FE298 does not update two effects')
    s = s[:i] + body.replace('\tsub_82467838(ctx, base);\n', f'\tBejeweled3BallEffectUpdate(ctx, base);  // {MARK}\n') + s[j:]
    first, rest = s.split('\n', 1)
    todo[hits[0]] = first + f'\nvoid Bejeweled3BallEffectUpdate(PPCContext& ctx, uint8_t* base);  // {MARK}\n' + rest
for p, s in todo.items():
    p.write_text(s)
    print('fx_share:', p.name)
