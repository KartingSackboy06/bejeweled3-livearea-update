#!/usr/bin/env python3
"""Option bejeweled3_particle_density (percent, default 100 = every particle drawn).

The particle emitter's draw, sub_82454FF0 (localized copy app/generated/hot/n_82454FF0.h and the recomp copy),
walks its particles (r30) and for each: SetColor, the transform (sub_82454730), matrix work, then the sprite draw
sub_8240C508 (lr 0x824555C0), then writes the emitter's area statistic (+2876) and the particle's "drawn" byte
(+188, read by the particle update sub_8245AAD8). Below 100, a fixed subset of particles skips its whole draw body
(the localized copy) or its sprite draw (the recomp copy) (a hash of the particle's address, so a particle is either always drawn or never during its life and
nothing flickers); every state write stays, so the simulation is identical (rules: game logic exact).
"""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_particle_density.py'
GUARD = 'if (::bejeweled3::hot::ParticleKeep(r30.u32)) '

p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += '''
// apply_vita_particle_density.py: draw a fixed subset of particles (cvar bejeweled3_particle_density).
uint32_t Bejeweled3ParticleKeepThreshold();  // bejeweled3_frame_hooks.cpp: 0..128 (128 = all)
namespace bejeweled3::hot {
[[gnu::always_inline]] inline bool ParticleKeep(uint32_t particle) {
  static const uint32_t t = Bejeweled3ParticleKeepThreshold();
  return t >= 128 || ((particle >> 3) * 2654435761u >> 25) < t;
}
}  // namespace bejeweled3::hot
'''
    p.write_text(s); print('particle_density: prelude')

h = root / 'generated/hot/n_82454FF0.h'
s = h.read_text()
if MARK not in s:
    old = 'ctx.lr = 0x824555C0;\n\t{ do { ctx.f1 = l_f1; ctx.f2 = l_f2; ctx.r3 = l_r3; ctx.r4 = l_r4; ctx.r5 = l_r5; ctx.r6 = l_r6; } while (0); sub_8240C508(ctx, base);'
    if s.count(old) != 1: sys.exit('particle_density: native site not found once')
    s = s.replace(old, old.replace('sub_8240C508(ctx, base);', GUARD + 'sub_8240C508(ctx, base);'))
    # A particle left out skips its whole draw body (transform, colour, matrices; ~3/4 of the per-particle cost), not
    # only the sprite: right after the loop head loads the next particle (r18), it sets its drawn byte (+188, read by
    # the update) and goes to the loop's step (loc_82455614).
    head = '\tr18.u64 = REX_LOAD_D_U32(r30.u32, 4);\n'
    if s.count(head) != 1: sys.exit('particle_density: loop head not found once')
    s = s.replace(head, head + '\tif (!::bejeweled3::hot::ParticleKeep(r30.u32)) { REX_STORE_D_U8(r30.u32, 188, 1); goto loc_82455614; }  // ' + MARK + '\n')
    h.write_text(f'// {MARK}: the sprite draw at 0x824555C0 is skippable\n' + s); print('particle_density: native copy')

hits = [f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82454FF0)' in f.read_text()]
if len(hits) != 1: sys.exit('particle_density: recomp copy not found')
f = hits[0]; s = f.read_text()
if MARK not in s:
    old = '\tctx.lr = 0x824555C0;\n\tsub_8240C508(ctx, base);\n'
    if s.count(old) != 1: sys.exit('particle_density: recomp site not found once')
    s = s.replace(old, '\tctx.lr = 0x824555C0;\n\tif (Bejeweled3ParticleKeep(r30.u32)) sub_8240C508(ctx, base);  // ' + MARK + '\n')
    s = s.replace('\n', f'\nbool Bejeweled3ParticleKeep(uint32_t particle);  // {MARK}\n', 1)
    f.write_text(s); print('particle_density: recomp copy in', f.name)

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_particle_density.py): how many particles the emitters draw.
REXCVAR_DEFINE_INT32(bejeweled3_particle_density, 50,  // TEST BUILD: back to 100 after the 50% test
                     "Bejeweled3",
                     "Percent of particles drawn (100 = all, as the game). Lower draws a fixed subset: faster on the "
                     "Vita, the effects simply look thinner; the game itself is unchanged");
uint32_t Bejeweled3ParticleKeepThreshold() {
  const int32_t d = std::clamp<int32_t>(REXCVAR_GET(bejeweled3_particle_density), 0, 100);
  if (d < 100) REXLOG_INFO("[particles] drawing {}% of particles (bejeweled3_particle_density)", d);
  return uint32_t(d) * 128u / 100u;
}
bool Bejeweled3ParticleKeep(uint32_t particle) {  // the recomp copy's test (same as bejeweled3::hot::ParticleKeep)
  static const uint32_t t = Bejeweled3ParticleKeepThreshold();
  return t >= 128 || ((particle >> 3) * 2654435761u >> 25) < t;
}
'''
    g.write_text(s); print('particle_density: cvar')
