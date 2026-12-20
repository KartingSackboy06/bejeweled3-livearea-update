#!/usr/bin/env python3
"""Option bejeweled3_particle_update_every (default 4: 25 updates a second of game time; the user: visual animation at 30 fps or less): particle emitters update on every Nth game update.

The emitter update sub_8245AAD8 (r3 = the emitter) advances by [r3+2880] / 100 per call (f0 = 100 / [+2880] at its
start). Its three call sites in sub_82467838 (localized copy app/generated/hot/n_82467838.h and the recomp copy) now
go through Bejeweled3ParticleUpdate: each emitter (keyed by r3 and r6, the list it updates) runs on one call in N,
with [+2880] multiplied by N for that call, so effects keep their timing and lifetimes, at 1/N of the update cost.
Particles are purely visual (the user, 2026-12-17); their random numbers come from the emitter's own MTRand (+112,
sub_82451088), not the game's. The game's RNG and board logic are untouched. 1 = every update, as the game.
"""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_particle_rate.py'
DECL = f'void Bejeweled3ParticleUpdate(PPCContext& ctx, uint8_t* base);  // {MARK}\n'

h = root / 'generated/hot/n_82467838.h'
s = h.read_text()
if MARK not in s:
    n = s.count('sub_8245AAD8(ctx, base);')
    if n != 3: sys.exit(f'particle_rate: {n} native call sites (want 3)')
    s = s.replace(' sub_8245AAD8(ctx, base);', ' Bejeweled3ParticleUpdate(ctx, base);')
    h.write_text(f'// {MARK}: the emitter updates go through Bejeweled3ParticleUpdate\n' + DECL + s)
    print('particle_rate: native copy')

hits = [f for f in (root / 'generated/default').glob('bejeweled3_recomp.*.cpp') if 'DEFINE_REX_FUNC(sub_82467838)' in f.read_text()]
if len(hits) != 1: sys.exit('particle_rate: recomp copy not found')
f = hits[0]; s = f.read_text()
if MARK not in s:
    i = s.index('DEFINE_REX_FUNC(sub_82467838)'); j = s.index('\nDEFINE_REX_FUNC(', i + 10) if '\nDEFINE_REX_FUNC(' in s[i + 10:] else len(s)
    body = s[i:j]
    if body.count('\tsub_8245AAD8(ctx, base);') != 3: sys.exit('particle_rate: recomp call sites')
    body = body.replace('\tsub_8245AAD8(ctx, base);', '\tBejeweled3ParticleUpdate(ctx, base);  // ' + MARK)
    s = s[:i] + body + s[j:]
    s = s.replace('\n', '\n' + DECL, 1)
    f.write_text(s); print('particle_rate: recomp copy in', f.name)

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_particle_rate.py): particle emitters update on every Nth game update.
REXCVAR_DEFINE_INT32(bejeweled3_particle_update_every, 4, "Bejeweled3",
                     "Particle effects update on every Nth game update with an N times longer step (same timing, "
                     "less work; 1 = every update, as the game). Purely visual");
extern "C" REX_FUNC(sub_8245AAD8);
void Bejeweled3ParticleUpdate(PPCContext& ctx, uint8_t* base) {
  static const uint32_t every = uint32_t(std::clamp<int32_t>(REXCVAR_GET(bejeweled3_particle_update_every), 1, 8));
  if (every == 1) {
    sub_8245AAD8(ctx, base);
    return;
  }
  struct Slot { uint32_t key; uint32_t n; };
  static Slot table[512];
  const uint32_t key = ctx.r3.u32 * 33u ^ ctx.r6.u32;
  Slot& sl = table[(key ^ (key >> 9)) & 511];
  if (sl.key != key) { sl.key = key; sl.n = 0; }
  if (sl.n++ % every != 0) return;  // this emitter's turn comes later; nothing changes now
  uint8_t* const rate = ::rex::memory::GuestPtr(base, ctx.r3.u32 + 2880);
  uint32_t be;
  std::memcpy(&be, rate, 4);
  const uint32_t saved = be;
  uint32_t v = __builtin_bswap32(be);
  float r;
  std::memcpy(&r, &v, 4);
  r *= float(every);
  std::memcpy(&v, &r, 4);
  be = __builtin_bswap32(v);
  std::memcpy(rate, &be, 4);
  sub_8245AAD8(ctx, base);
  std::memcpy(rate, &saved, 4);
}
'''
    g.write_text(s); print('particle_rate: cvar and wrapper')
