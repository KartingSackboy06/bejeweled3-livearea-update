#!/usr/bin/env python3
"""Particle random numbers from a host xorshift instead of the emitter's MTRand (purely visual; the user, 2026-12-17).

sub_82451088(r3 = effect): f1 = float(MTRand(effect+112) % 10,000,000) * 1e-7 (0..1);
sub_82451028(r3 = effect): f1 = float(MTRand(effect+112) % 20,000,000) * 1e-7 - 1 (-1..1, fmsubs).
Their callers are all particle code (sub_824510E0, sub_82453CB8, sub_824596B8, sub_8245AAD8). Every call of the two in
the generated code (localized copies and recomp copies) now calls Bejeweled3FxRand01 / Bejeweled3FxRandPm1, which set
f1 the same way from a xorshift32 (main thread). The other registers the originals clobber are volatile and dead after
the call. The game's own RNG (MTRand::Next on the game's instance) is untouched: only the effects' private generators
stop being advanced.
"""
import re, sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_particle_rng.py'
DECL = (f'void Bejeweled3FxRand01(PPCContext& ctx, uint8_t* base);  // {MARK}\n'
        f'void Bejeweled3FxRandPm1(PPCContext& ctx, uint8_t* base);  // {MARK}\n')
pat = re.compile(r'\b(?:__imp__)?sub_(82451088|82451028)\(ctx, base\)')
total = 0
# A localized copy made after this patch ran on the recomp code (localize_native.py reads the patched recomp) already
# calls the two helpers but declares them REX_EXTERN (extern "C"): give it the C++ declarations instead.
for f in (root / 'generated/hot').glob('n_*.h'):
    s = f.read_text()
    if 'REX_EXTERN(Bejeweled3FxRand' not in s: continue
    s = re.sub(r'REX_EXTERN\(Bejeweled3FxRand(01|Pm1)\);\n', '', s)
    f.write_text(f'// {MARK}: helper declarations (copy made from the patched recomp code)\n' + DECL + s)
    print(f'particle_rng: declarations fixed in {f.name}')
for f in list((root / 'generated/hot').glob('*.h')) + list((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    s = f.read_text()
    if MARK in s or not pat.search(s): continue
    n = [0]
    def rep(m):
        n[0] += 1
        return ('Bejeweled3FxRand01' if m.group(1) == '82451088' else 'Bejeweled3FxRandPm1') + '(ctx, base)'
    s = pat.sub(rep, s)
    s = (f'// {MARK}: {n[0]} particle random call(s)\n' + DECL + s) if f.suffix == '.h' else s.replace('\n', '\n' + DECL, 1)
    f.write_text(s); total += n[0]
print(f'particle_rng: {total} call sites')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += r'''
// bejeweled3-vita (apply_vita_particle_rng.py): the particle effects' random numbers from a xorshift32.
namespace {
uint32_t g_fx_rand = 0x9E3779B9u;
inline uint32_t FxRandNext() {
  uint32_t x = g_fx_rand;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return g_fx_rand = x;
}
}  // namespace
void Bejeweled3FxRand01(PPCContext& ctx, uint8_t*) {  // as sub_82451088: 0..1
  ctx.f1.f64 = double(float(double(float(FxRandNext() % 10000000u)) * double(1.0e-7f)));
}
void Bejeweled3FxRandPm1(PPCContext& ctx, uint8_t*) {  // as sub_82451028: -1..1
  ctx.f1.f64 = double(float(double(float(FxRandNext() % 20000000u)) * double(1.0e-7f) - 1.0));
}
'''
    g.write_text(s); print('particle_rng: generator')
