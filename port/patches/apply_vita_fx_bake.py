#!/usr/bin/env python3
"""FX bake, first stage (port/FX_BAKE.md): chosen particle effects are drawn from a flipbook baked on the device.

PIEffect::Draw (sub_824562B8, hookable: its callers use the sub_ name) is hooked. For an effect whose definition
(effect+2760) belongs to a template in kFxBakeCfg, the key is (definition, visible-layer mask) (the star gem keeps
one layer per gem colour). The first draws of a new key bake it a few frames at a time while the effect is still
drawn live:
  - a render target from the game's pool (sub_8243A970 with our own one-word holder, never given back),
    cleared to opaque black (additive drawing then leaves alpha at 1 and the colour sum exact);
  - a private copy of the template (sub_82462580) with the same layer visibility and colour 255, moved into the
    cell by its transform (effect+2924: m00 m01 tx / m10 m11 ty), stepped with sub_82467838 four ticks per frame
    (25 Hz, the particle rate) after a warm-up, drawn with the game's own PIEffect::Draw into the cell (clip rect
    g+32..+44), at full particle density;
  - looping effects get xfade extra frames that are crossfaded into the start at runtime (no seam).
When ready, the effect is drawn as one additive quad per frame (two while crossfading): frame from the copy's
tick counter (effect+2812), colour = the effect colour (effect+2884..2896), at the effect's position and scale.
The real update keeps running (lifetime unchanged). cvar bejeweled3_fx_bake (default on). Visual-only."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_fx_bake.py'

p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    a = '  return t >= 128 || ((particle >> 3) * 2654435761u >> 25) < t;\n}\n}  // namespace bejeweled3::hot\n'
    if s.count(a) != 1: sys.exit('fx_bake: ParticleKeep not found once')
    s = s.replace('uint32_t Bejeweled3ParticleKeepThreshold();  // bejeweled3_frame_hooks.cpp: 0..128 (128 = all)\n',
                  'uint32_t Bejeweled3ParticleKeepThreshold();  // bejeweled3_frame_hooks.cpp: 0..128 (128 = all)\n'
                  'extern bool g_bj3_fx_baking;  // ' + MARK + ': full density while baking\n'
                  'extern uint32_t g_bj3_fx_keep_scale;  // ' + MARK + ': per-effect density on top (128 = as set)\n', 1)
    s = s.replace(a, '  const uint32_t tt = (t * g_bj3_fx_keep_scale) >> 7;\n'
                  '  return g_bj3_fx_baking || tt >= 128 || ((particle >> 3) * 2654435761u >> 25) < tt;\n}\n}  // namespace bejeweled3::hot\n', 1)
    p.write_text(s); print('fx_bake: prelude')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if 'void Bejeweled3FxBakeFrame(PPCContext& ctx, uint8_t* base) {' not in s:
    if 'Bejeweled3FxName' not in s: sys.exit('fx_bake: apply_vita_fx_census.py and apply_vita_particle_size_guard.py first')
    s = s.replace('bool Bejeweled3ParticleKeep(uint32_t particle) {  // the recomp copy\'s test (same as bejeweled3::hot::ParticleKeep)\n'
                  '  static const uint32_t t = Bejeweled3ParticleKeepThreshold();\n'
                  '  return t >= 128 || ((particle >> 3) * 2654435761u >> 25) < t;\n',
                  'bool g_bj3_fx_baking = false;  // ' + MARK + '\n'
                  'uint32_t g_bj3_fx_keep_scale = 128;  // ' + MARK + '\n'
                  'bool Bejeweled3ParticleKeep(uint32_t particle) {  // the recomp copy\'s test (same as bejeweled3::hot::ParticleKeep)\n'
                  '  static const uint32_t t = Bejeweled3ParticleKeepThreshold();\n'
                  '  const uint32_t tt = (t * g_bj3_fx_keep_scale) >> 7;\n'
                  '  return g_bj3_fx_baking || tt >= 128 || ((particle >> 3) * 2654435761u >> 25) < tt;\n', 1)
    if 'bool g_bj3_fx_baking' not in s: sys.exit('fx_bake: recomp ParticleKeep not found')
    s += '\n' + (pathlib.Path(__file__).with_name('fx_bake_block.cpp')).read_text()
    c = '  Bejeweled3FxSizeGuardFrame();  // apply_vita_particle_size_guard.py\n'
    if s.count(c) != 1: sys.exit('fx_bake: size guard frame call not found once')
    s = s.replace(c, c + '  Bejeweled3FxBakeFrame(ctx, base);  // ' + MARK + '\n', 1)
    s = s.replace('void Bejeweled3FxSizeGuardFrame();\nREX_HOOK_RAW(sub_8254EFD0) {',
                  'void Bejeweled3FxSizeGuardFrame();\nvoid Bejeweled3FxBakeFrame(PPCContext& ctx, uint8_t* base);\nREX_HOOK_RAW(sub_8254EFD0) {', 1)
    g.write_text(s); print('fx_bake: hook + baker')

# sub_824562B8 is a localized native (its dispatcher defines the sub_ symbol), so instead of a hook every call site
# goes to Bejeweled3FxDraw, which calls sub_824562B8 for the real draw.
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if 'REX_HOOK_RAW(sub_824562B8) {' in s:
    a = s.index('REX_HOOK_RAW(sub_824562B8) {')
    body = s[a:]
    body = body.replace('REX_HOOK_RAW(sub_824562B8) {', 'void Bejeweled3FxDraw(PPCContext& ctx, uint8_t* base) {', 1)
    body = body.replace('__imp__sub_824562B8(ctx, base);', 'sub_824562B8(ctx, base);')
    s = s[:a] + body
    s = s.replace('    ctx.r3.u64 = b.dup; ctx.r4.u64 = g;\n    __imp__sub_824562B8(ctx, base);',
                  '    ctx.r3.u64 = b.dup; ctx.r4.u64 = g;\n    sub_824562B8(ctx, base);', 1)
    s = s.replace('extern "C" REX_FUNC(__imp__sub_824562B8);  // PIEffect::Draw(effect, g)',
                  'extern "C" REX_FUNC(sub_824562B8);  // PIEffect::Draw(effect, g) (localized native dispatcher)', 1)
    g.write_text(s); print('fx_bake: draw entry is Bejeweled3FxDraw')
import re
DECL = 'void Bejeweled3FxDraw(PPCContext& ctx, uint8_t* base);  // ' + MARK + '\n'
call = re.compile(r'(?<![_A-Za-z0-9])sub_824562B8\(ctx, base\)')
n = 0
for f in sorted((root / 'generated').glob('*/*')):
    if f.suffix not in ('.cpp', '.h'): continue
    t = f.read_text(errors='ignore')
    if not call.search(t) or MARK in t: continue
    t, k = call.subn('Bejeweled3FxDraw(ctx, base)', t)
    i = t.index('\n', t.rindex('#include')) + 1 if '#include' in t else 0
    t = t[:i] + DECL + t[i:]
    f.write_text(t); n += k
print(f'fx_bake: {n} PIEffect::Draw call sites redirected')
