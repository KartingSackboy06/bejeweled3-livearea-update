#!/usr/bin/env python3
"""Per-effect particle census for the fx bake plan (docs: port/FX_BAKE.md).

Every PIEffect copy shares its template's definition pointer at effect+2760, so the emitter draw (sub_82454FF0,
r3 = effect) can count work per effect type without hooking the spawn (all spawn calls are direct __imp__ calls).
Every 300 drawn frames the log gets '[fxcensus]' lines: the top effect types by particles drawn, per drawn frame,
with the emitter draws, particles walked/drawn, the particle position box (+108/+112) and the largest sprite image.
Names come from the game's own PIEFFECT_* strings at runtime (table: template global -> name string address);
effects without a global (background PAM effects) show as def_XXXXXXXX. Main thread only, plain counters."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_fx_census.py'
PAIRS = pathlib.Path(__file__).with_name('fx_census_pairs.inc')

p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += f'''
// {MARK}: per-effect-type counters (bejeweled3_frame_hooks.cpp owns and reports them)
struct Bj3FxCensusSlot {{ uint32_t def, emitters, walked, drawn; float x0, y0, x1, y1; uint32_t img_w, img_h, additive; }};
extern Bj3FxCensusSlot* g_bj3_fx_cur;
Bj3FxCensusSlot* Bj3FxCensusSlotFor(uint32_t def);
'''
    p.write_text(s); print('fx_census: prelude')

h = root / 'generated/hot/n_82454FF0.h'
s = h.read_text()
if MARK not in s:
    a = '  ++g_bj3_fx_emitters;  // apply_vita_particle_stats.py\n'
    b = '\t++g_bj3_fx_particles;  // apply_vita_particle_stats.py\n'
    c = '\t++g_bj3_fx_drawn;  // apply_vita_particle_stats.py\n'
    for x in (a, b, c):
        if s.count(x) != 1: sys.exit(f'fx_census: anchor not found once (apply_vita_particle_stats.py first): {x!r}')
    s = s.replace(a, a + '  g_bj3_fx_cur = Bj3FxCensusSlotFor(REX_LOAD_U32(ctx.r3.u32 + 2760)); ++g_bj3_fx_cur->emitters;  // ' + MARK + '\n')
    s = s.replace(b, b + '\t++g_bj3_fx_cur->walked;  // ' + MARK + '\n')
    s = s.replace(c, c + '\t{ Bj3FxCensusSlot* cs = g_bj3_fx_cur; ++cs->drawn; cs->additive += REX_LOAD_U32(r22.u32 + 100) != 0;  // ' + MARK + '\n'
                  '\t  uint32_t ux = REX_LOAD_U32(r30.u32 + 108), uy = REX_LOAD_U32(r30.u32 + 112); float px, py; __builtin_memcpy(&px, &ux, 4); __builtin_memcpy(&py, &uy, 4);\n'
                  '\t  cs->x0 = std::min(cs->x0, px); cs->x1 = std::max(cs->x1, px); cs->y0 = std::min(cs->y0, py); cs->y1 = std::max(cs->y1, py);\n'
                  '\t  cs->img_w = std::max(cs->img_w, REX_LOAD_U32(r27.u32 + 44)); cs->img_h = std::max(cs->img_h, REX_LOAD_U32(r27.u32 + 48)); }\n')
    h.write_text(s); print('fx_census: native counters')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    pairs = PAIRS.read_text().strip()
    s += r'''
// bejeweled3-vita (apply_vita_fx_census.py): per-effect-type census, reported with the [particles] line.
struct Bj3FxCensusSlot { uint32_t def, emitters, walked, drawn; float x0, y0, x1, y1; uint32_t img_w, img_h, additive; };  // same as bejeweled3_hot_prelude.h
namespace {
constexpr uint32_t kFxCensusSlots = 128;
Bj3FxCensusSlot g_fx_census[kFxCensusSlots];
Bj3FxCensusSlot g_fx_census_overflow;
// PIEFFECT_* template global -> address of its name string (both in the game image; names are read at runtime).
constexpr std::pair<uint32_t, uint32_t> kFxNames[] = {
''' + pairs + r'''
};
void FxCensusResetSlot(Bj3FxCensusSlot& c, uint32_t def) {
  c = Bj3FxCensusSlot{def, 0, 0, 0, 1e30f, 1e30f, -1e30f, -1e30f, 0, 0, 0};
}
}  // namespace
Bj3FxCensusSlot* g_bj3_fx_cur = &g_fx_census_overflow;
Bj3FxCensusSlot* Bj3FxCensusSlotFor(uint32_t def) {
  uint32_t i = (def >> 3) * 2654435761u >> 25;  // 0..127
  for (uint32_t n = 0; n < kFxCensusSlots; ++n, i = (i + 1) & (kFxCensusSlots - 1)) {
    Bj3FxCensusSlot& c = g_fx_census[i];
    if (c.def == def) return &c;
    if (c.def == 0) { FxCensusResetSlot(c, def); return &c; }
  }
  return &g_fx_census_overflow;
}
uint8_t* g_bj3_fx_census_base = nullptr;  // set by the sub_8254EFD0 hook
void Bejeweled3FxCensusReport(uint32_t frames) {
  uint8_t* const base = g_bj3_fx_census_base;
  if (!base) return;
  std::vector<Bj3FxCensusSlot*> v;
  for (auto& c : g_fx_census) if (c.def && c.emitters) v.push_back(&c);
  std::sort(v.begin(), v.end(), [](auto* a, auto* b) { return a->drawn > b->drawn; });
  if (v.size() > 12) v.resize(12);
  for (Bj3FxCensusSlot* c : v) {
    std::string name = fmt::format("def_{:08X}", c->def);
    for (auto [glob, str] : kFxNames) {
      const uint32_t tmpl = BgLoad32(base, glob);
      if (tmpl && BgLoad32(base, tmpl + 2760) == c->def) { name = reinterpret_cast<const char*>(::rex::memory::GuestPtr(base, str)); break; }
    }
    REXLOG_INFO("[fxcensus] {}: emitter draws {:.1f}, walked {:.1f}, drawn {:.1f} per frame; pos x {:.0f}..{:.0f} "
                "y {:.0f}..{:.0f}; image up to {}x{}; additive {:.0f}%",
                name, double(c->emitters) / frames, double(c->walked) / frames, double(c->drawn) / frames,
                c->x0, c->x1, c->y0, c->y1, c->img_w, c->img_h, c->drawn ? 100.0 * c->additive / c->drawn : 0.0);
  }
  for (auto& c : g_fx_census) c = Bj3FxCensusSlot{};  // defs can be freed and reused between reports
  g_bj3_fx_cur = &g_fx_census_overflow;
}
'''
    a = '  REXLOG_INFO("[particles] per drawn frame over {} frames:'
    if s.count(a) != 1: sys.exit('fx_census: [particles] report not found once')
    s = s.replace(a, '  Bejeweled3FxCensusReport(frames);  // ' + MARK + '\n' + a, 1)
    a2 = '  Bejeweled3ParticleStatsFrame();  // apply_vita_particle_stats.py\n'
    if s.count(a2) != 1: sys.exit('fx_census: stats call not found once')
    s = s.replace(a2, '  g_bj3_fx_census_base = base;  // ' + MARK + '\n' + a2, 1)
    s = s.replace('REX_HOOK_RAW(sub_8254EFD0) {', 'extern uint8_t* g_bj3_fx_census_base;\nREX_HOOK_RAW(sub_8254EFD0) {', 1)
    if '#include <vector>' not in s: s = s.replace('#include <algorithm>\n', '#include <algorithm>\n#include <string>\n#include <vector>\n', 1)
    s = s.replace('// bejeweled3-vita (apply_vita_particle_stats.py): the [particles] line',
                  'void Bejeweled3FxCensusReport(uint32_t frames);\n// bejeweled3-vita (apply_vita_particle_stats.py): the [particles] line', 1)
    g.write_text(s); print('fx_census: report')
