#!/usr/bin/env python3
"""The Quest selection screen's relics, quest_native_block.h (2026-12-19, NATIVE_REWRITE_PLAN.md): updates out of sight slower, ribbon particles at the
effects' normal rate, a ribbon in one draw call. After apply_vita_effect_turn.py. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
gen = root / 'generated/default'
MARK = 'apply_vita_quest.py'
src = (pathlib.Path(__file__).parent / 'quest_native_block.h').read_text()
dst = root / 'generated/hot/bj3_quest_native.h'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('quest:', dst.name)


def edit(func, old, new, decl):
    p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if f'DEFINE_REX_FUNC({func})' in f.read_text())
    s = p.read_text()
    i = s.index(f'DEFINE_REX_FUNC({func})')
    j = s.index('\nDEFINE_REX_FUNC(', i + 10) if '\nDEFINE_REX_FUNC(' in s[i + 10:] else len(s)
    body = s[i:j]
    if MARK in body:
        return
    if body.count(old) != 1:
        sys.exit(f'quest: {func} hook point ({body.count(old)})')
    s = s[:i] + body.replace(old, new) + s[j:]
    if decl not in s:
        s = s.replace('\n', '\n' + decl + '\n', 1)
    p.write_text(s)
    print('quest:', func, p.name)


INC = f'#include "../hot/bj3_quest_native.h"  // {MARK}'
edit('sub_8296F5F0', '\t__imp__sub_8296BF20(ctx, base);\n', f'\tif (!::bejeweled3::quest::Wait(base, ctx.r3.u32)) __imp__sub_8296BF20(ctx, base);  // {MARK}\n', INC)
p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_8296F5F0)' in f.read_text())
s = p.read_text()
old = '\t__imp__sub_82965650(ctx, base);\n'
if old in s:
    if s.count(old) != 1:
        sys.exit('quest: lines hook')
    p.write_text(s.replace(old, f'\tif (!::bejeweled3::quest::WaitLines(base, ctx.r3.u32)) __imp__sub_82965650(ctx, base);  // {MARK}\n'))
    print('quest: lines', p.name)
p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_8296F5F0)' in f.read_text())
s = p.read_text()
old = 'if (!::bejeweled3::quest::WaitLines(base, ctx.r3.u32)) __imp__'
if old in s:  # 2026-12-20: only the places, once the points are there
    p.write_text(s.replace(old, 'if (!::bejeweled3::quest::WaitLines(base, ctx.r3.u32) && !::bejeweled3::quest::Lines(base, ctx.r3.u32)) __imp__'))
    print('quest: places only', p.name)
edit('sub_82963260', '\tsub_82467838(ctx, base);\n', f'\tBj3QuestEffect(ctx, base);  // {MARK}\n', f'void Bj3QuestEffect(PPCContext& ctx, uint8_t* base);  // {MARK}')
edit('sub_82968528', '\nloc_829686F4:\n', f'\n\tif (::bejeweled3::quest::Ribbon(ctx, base, r30.u32, r24.u32, r28.u32, f28.f64, f23.f64)) goto loc_82968AD8;  // {MARK}\nloc_829686F4:\n', INC)
for label, after, call in (('8296C21C', '8296C320', '1904, r26.u32 + 736, r26.u32 + 1096'), ('8296C340', '8296C444', '1920, r26.u32 + 856, r26.u32 + 1216')):
    p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_8296BF20)' in f.read_text())
    s = p.read_text()
    if f'Sparkles(ctx, base, r26.u32 + {call})' in s:
        continue
    old = f'\nloc_{label}:\n'
    if s.count(old) != 1:
        sys.exit('quest: sparkles hook')
    s = s.replace(old, f'\n\tif (::bejeweled3::quest::Sparkles(ctx, base, r26.u32 + {call})) goto loc_{after};  // {MARK}{old}')
    if INC not in s:
        s = s.replace('\n', '\n' + INC + '\n', 1)
    p.write_text(s)
    print('quest: sparkles', label)
# Ice Storm: the effects of the ice columns (+864, +868) and the two of the board itself (water, snow), the same rate
for func in ('sub_829B12D0', 'sub_829B6870'):
    p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if f'DEFINE_REX_FUNC({func})' in f.read_text())
    s = p.read_text()
    i = s.index(f'DEFINE_REX_FUNC({func})')
    j = s.index('\nDEFINE_REX_FUNC(', i + 10) if '\nDEFINE_REX_FUNC(' in s[i + 10:] else len(s)
    if MARK in s[i:j]:
        continue
    old = '\tsub_82467838(ctx, base);\n'
    if s[i:j].count(old) != 2:
        sys.exit(f'quest: {func} hook ({s[i:j].count(old)})')
    s = s[:i] + s[i:j].replace(old, f'\tBj3QuestEffect(ctx, base);  // {MARK}\n') + s[j:]
    decl = f'void Bj3QuestEffect(PPCContext& ctx, uint8_t* base);  // {MARK}\n'
    if decl not in s:
        s = s.replace('\n', '\n' + decl, 1)
    p.write_text(s)
    print('quest: ice', func, p.name)
g = root / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
if MARK not in t:
    g.write_text(t.rstrip('\n') + f'''

// {MARK}: the relics' ribbons, the effects' normal rate
void Bj3QuestEffect(PPCContext& ctx, uint8_t* base) {{
  static const bool off = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/noquest.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
  if (off) sub_82467838(ctx, base); else FxEffectUpdateOwn(ctx, base);
}}
''')
    print('quest:', g.name)

# 2026-12-20: the ribbons' effects half as often again (every 8th update, 12 a second: the relic's picture is not renewed more often)
t = g.read_text()
if 'g_fx_turn_slower' not in t:
    head = 'void Bejeweled3EffectUpdate(PPCContext& ctx, uint8_t* base) {\n'  # its name until apply_vita_fx_share.py
    if head not in t:
        head = 'static void FxEffectUpdateOwn(PPCContext& ctx, uint8_t* base) {\n'
    for old, new in ((head, f'static uint32_t g_fx_turn_slower = 1;  // {MARK}: 2 for the relics\' ribbons\n' + head),
                     ('  t.wait = every;\n', '  t.wait = std::min(8u, every * g_fx_turn_slower);\n')):
        if t.count(old) != 1:
            sys.exit(f'quest: ribbons hook ({t.count(old)})')
        t = t.replace(old, new)
    t = t.rstrip('\n') + f'''

// {MARK}: a ribbon of a relic
void Bj3QuestRibbonEffect(PPCContext& ctx, uint8_t* base) {{
  g_fx_turn_slower = 2;
  Bj3QuestEffect(ctx, base);
  g_fx_turn_slower = 1;
}}
'''
    g.write_text(t)
    print('quest: ribbons', g.name)
p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82963260)' in f.read_text())
s = p.read_text()
if 'Bj3QuestRibbonEffect' not in s:
    i = s.index('DEFINE_REX_FUNC(sub_82963260)')
    old = f'\tBj3QuestEffect(ctx, base);  // {MARK}\n'
    j = s.index(old, i)
    if j - i > 6000:
        sys.exit('quest: ribbon call')
    s = s[:j] + f'\tBj3QuestRibbonEffect(ctx, base);  // {MARK}\n' + s[j + len(old):]
    s = s.replace('\n', f'\nvoid Bj3QuestRibbonEffect(PPCContext& ctx, uint8_t* base);  // {MARK}\n', 1)
    p.write_text(s)
    print('quest: ribbon call', p.name)

# The temple behind the relics (a 3D scene of 12,400 corners, see-through, ~40 ms of GPU): drawn into a picture of its own 12 times a second
p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_8296DAB0)' in f.read_text())
s = p.read_text()
if 'Bj3QuestBackdrop' not in s:
    old = '\tctx.lr = 0x8296DCAC;\n\tREX_CALL_INDIRECT_FUNC(ctr.u32);\n'
    if s.count(old) != 1:
        sys.exit('quest: backdrop hook')
    s = s.replace(old, f'\tctx.lr = 0x8296DCAC;\n\tif (!Bj3QuestBackdrop(ctx, base, r27.u32, r31.u32 + 944, ctr.u32)) REX_CALL_INDIRECT_FUNC(ctr.u32);  // {MARK}\n')
    s = s.replace('\n', f'\nbool Bj3QuestBackdrop(PPCContext& ctx, uint8_t* base, uint32_t g3d, uint32_t matrix, uint32_t target);  // {MARK}\n', 1)
    p.write_text(s)
    print('quest: backdrop', p.name)
# and the same scene where a Background widget without a still of its own draws it (82A61020, after apply_vita_static_bg.py)
p = next(f for f in gen.glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82A61020)' in f.read_text())
s = p.read_text()
if 'bg, backdrop' not in s:
    old = 'if (!Bejeweled3StaticBackground(ctx, base, r30.u32)) REX_CALL'
    if s.count(old) != 1:
        sys.exit('quest: background hook')
    s = s.replace(old, 'if (!Bejeweled3StaticBackground(ctx, base, r30.u32) && !Bj3QuestBackdrop(ctx, base, r25.u32, REX_LOAD_D_U8(r30.u32, 257) ? ctx.r1.u32 + 96 : 0, ctr.u32)) /* bg, backdrop */ REX_CALL')
    if 'bool Bj3QuestBackdrop(' not in s:
        s = s.replace('\n', f'\nbool Bj3QuestBackdrop(PPCContext& ctx, uint8_t* base, uint32_t g3d, uint32_t matrix, uint32_t target);  // {MARK}\n', 1)
    p.write_text(s)
    print('quest: background', p.name)
t = g.read_text()
block = (pathlib.Path(__file__).parent / 'quest_backdrop_block.cpp').read_text()
a, z = '// quest_backdrop begin\n', '// quest_backdrop end\n'
if a in t:
    t = t[:t.index(a)] + t[t.index(z) + len(z):]
new = t.rstrip('\n') + '\n\n' + a + block + z
# the level backgrounds' pictures (apply_vita_static_bg.py) the same way
old = '    Bejeweled3BgCallGuest(ctx, base, draw);                               // the animation\'s Draw into it\n'
if 'Bejeweled3BgSolid(ctx, base, gl' not in new:
    if new.count(old) != 1:
        sys.exit('quest: background refresh')
    new = new.replace(old, old + f'    Bejeweled3BgSolid(ctx, base, gl, fr1 + 100, cur);  // {MARK}\n')
    new = new.replace('void Bejeweled3BgRefresh(PPCContext& ctx, uint8_t* base) {\n', f'void Bejeweled3BgSolid(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t colour, uint32_t picture);  // {MARK}\nvoid Bejeweled3BgRefresh(PPCContext& ctx, uint8_t* base) {{\n', 1)
if new != g.read_text():
    g.write_text(new)
    print('quest: backdrop code')
