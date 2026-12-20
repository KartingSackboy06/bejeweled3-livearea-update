#!/usr/bin/env python3
"""Particle size guard (c18): the user saw one particle fill the whole screen for a frame at the end of the
hyperspace transition (c16). Before each particle sprite (sub_8240C508 in sub_82454FF0) the on-screen size is
taken from the transform (r5: 3x3 row-major, +0 m00 +4 m01 +12 m10 +16 m11) and the source rect (r6: x, y, w, h).
A sprite larger than bejeweled3_particle_log_size (default 2000) is logged, larger than bejeweled3_particle_max_size
(default 4000; the menu's own rotating ray reaches ~2800, also at 100 Hz updates) skipped and logged
('[particles] oversized sprite ...', first 40 then one per 300 drawn frames) with the effect's name, its frame
number (effect+2816), the particle's age fields and the transform, to find the cause. Visual-only."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_particle_size_guard.py'

p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += f'''
// {MARK}: false = skip this particle sprite (larger than bejeweled3_particle_max_size on screen)
bool Bj3FxSizeOk(uint8_t* base, uint32_t xform, uint32_t rect, uint32_t effect, uint32_t particle);
'''
    p.write_text(s); print('size_guard: prelude')

h = root / 'generated/hot/n_82454FF0.h'
s = h.read_text()
if MARK not in s:
    a = 'if (::bejeweled3::hot::ParticleKeep(r30.u32)) sub_8240C508(ctx, base);'
    if s.count(a) != 1: sys.exit('size_guard: sprite call not found once')
    s = s.replace(a, 'if (::bejeweled3::hot::ParticleKeep(r30.u32) && Bj3FxSizeOk(base, ctx.r5.u32, ctx.r6.u32, r28.u32, r30.u32)) sub_8240C508(ctx, base); /* ' + MARK + ' */')
    h.write_text(s); print('size_guard: native call site')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    if 'apply_vita_fx_census.py' not in s: sys.exit('size_guard: apply_vita_fx_census.py first (name table)')
    s += r'''
// bejeweled3-vita (apply_vita_particle_size_guard.py): skip and log particle sprites far larger than the screen.
REXCVAR_DEFINE_INT32(bejeweled3_particle_max_size, 4000, "Bejeweled3",
                     "Skip particle sprites larger than this many pixels on screen (0 = off)");
REXCVAR_DEFINE_INT32(bejeweled3_particle_log_size, 2000, "Bejeweled3",
                     "Log particle sprites larger than this many pixels on screen (0 = off)");
namespace {
float FxLoadF(uint8_t* base, uint32_t a) {
  const uint32_t u = BgLoad32(base, a);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
uint32_t g_fx_oversized = 0, g_fx_oversized_frame = 0;
}  // namespace
// Set by the fx baker (apply_vita_fx_bake.py): measuring mode (sprites are not drawn; their reach from the effect
// origin is recorded) and one effect with its own size limit (PIEFFECT_GEM_LANDING_FX blows up to 17000+ px for a
// frame when new gems land after hyperspace; its real particles are gem-sized).
bool g_bj3_fx_measuring = false;
float g_bj3_fx_reach = 0.0f;
uint32_t g_bj3_fx_small_def = 0;
std::string Bejeweled3FxName(uint8_t* base, uint32_t def);
bool Bj3FxSizeOk(uint8_t* base, uint32_t xform, uint32_t rect, uint32_t effect, uint32_t particle) {
  int32_t lim = REXCVAR_GET(bejeweled3_particle_max_size);
  const int32_t log_lim = REXCVAR_GET(bejeweled3_particle_log_size);
  if (lim <= 0 && log_lim <= 0 && !g_bj3_fx_measuring) return true;
  const float m00 = FxLoadF(base, xform), m01 = FxLoadF(base, xform + 4);
  const float m10 = FxLoadF(base, xform + 12), m11 = FxLoadF(base, xform + 16);
  const float w = float(int32_t(BgLoad32(base, rect + 8))), h = float(int32_t(BgLoad32(base, rect + 12)));
  const float sw = std::sqrt(m00 * m00 + m10 * m10) * w, sh = std::sqrt(m01 * m01 + m11 * m11) * h;
  if (g_bj3_fx_measuring) {  // the sprite is centred on the transform origin; reach = centre distance + half diagonal
    const float tx = FxLoadF(base, xform + 8), ty = FxLoadF(base, xform + 20);
    // Full diagonal (not half): safe whether the sprite is centred on its origin or anchored at a corner.
    const float r = std::max(std::fabs(tx), std::fabs(ty)) + std::sqrt(sw * sw + sh * sh);
    if (r == r && r < 4096.0f) g_bj3_fx_reach = std::max(g_bj3_fx_reach, r);
    return false;
  }
  if (lim > 1200 && g_bj3_fx_small_def && BgLoad32(base, effect + 2760) == g_bj3_fx_small_def) lim = 1200;
  const float big = float(log_lim > 0 ? std::min(log_lim, lim > 0 ? lim : log_lim) : lim);
  if (sw <= big && sh <= big && sw == sw && sh == sh) return true;  // NaN counts as oversized
  const bool skip = lim > 0 && !(sw <= float(lim) && sh <= float(lim));
  ++g_fx_oversized;
  if (g_fx_oversized <= 40 || g_fx_oversized_frame >= 300) {
    g_fx_oversized_frame = 0;
    REXLOG_INFO("[particles] oversized sprite {} (#{}): {} frame {:.1f}; {:.0f}x{:.0f} px from rect {}x{}; "
                "m {:.3f} {:.3f} {:.1f} / {:.3f} {:.3f} {:.1f}; particle {:08X} +20 {:.3f} +24 {:.3f} +184 {:.3f}",
                skip ? "skipped" : "drawn", g_fx_oversized, Bejeweled3FxName(base, BgLoad32(base, effect + 2760)), FxLoadF(base, effect + 2816),
                sw, sh, int32_t(BgLoad32(base, rect + 8)), int32_t(BgLoad32(base, rect + 12)), m00, m01,
                FxLoadF(base, xform + 8), m10, m11, FxLoadF(base, xform + 20), particle, FxLoadF(base, particle + 20),
                FxLoadF(base, particle + 24), FxLoadF(base, particle + 184));
  }
  return !skip;
}
void Bejeweled3FxSizeGuardFrame() { ++g_fx_oversized_frame; }
'''
    # Name lookup shared with the census report.
    a = '''    std::string name = fmt::format("def_{:08X}", c->def);
    for (auto [glob, str] : kFxNames) {
      const uint32_t tmpl = BgLoad32(base, glob);
      if (tmpl && BgLoad32(base, tmpl + 2760) == c->def) { name = reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, str)); break; }
    }
'''
    if s.count(a) != 1: sys.exit('size_guard: census name lookup not found once')
    s = s.replace(a, '    const std::string name = Bejeweled3FxName(base, c->def);\n', 1)
    b = 'void Bejeweled3FxCensusReport(uint32_t frames) {\n'
    s = s.replace(b, '''std::string Bejeweled3FxName(uint8_t* base, uint32_t def) {
  for (auto [glob, str] : kFxNames) {
    const uint32_t tmpl = BgLoad32(base, glob);
    if (tmpl && BgLoad32(base, tmpl + 2760) == def) return reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, str));
  }
  return fmt::format("def_{:08X}", def);
}
''' + b, 1)
    c = '  g_bj3_fx_census_base = base;  // apply_vita_fx_census.py\n'
    if s.count(c) != 1: sys.exit('size_guard: census base line not found once')
    s = s.replace(c, c + '  Bejeweled3FxSizeGuardFrame();  // ' + MARK + '\n', 1)
    s = s.replace('extern uint8_t* g_bj3_fx_census_base;\n', 'extern uint8_t* g_bj3_fx_census_base;\nvoid Bejeweled3FxSizeGuardFrame();\n', 1)
    if '#include <cmath>' not in s: s = s.replace('#include <algorithm>\n', '#include <algorithm>\n#include <cmath>\n', 1)
    g.write_text(s); print('size_guard: check + log')
