#!/usr/bin/env python3
"""[particles] statistics in the log (every 300 drawn frames): per drawn frame, the emitter draws (sub_82454FF0
calls), the particles they walk, the particles drawn (sprite calls), and emitter updates run / skipped by
bejeweled3_particle_update_every; averages and the worst frame. Plain counters on the main thread, nothing else."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.') / 'app'
MARK = 'apply_vita_particle_stats.py'

p = root / 'src/cpu/bejeweled3_hot_prelude.h'
s = p.read_text()
if MARK not in s:
    s += f'''
// {MARK}: particle counters (bejeweled3_frame_hooks.cpp reports them)
extern uint32_t g_bj3_fx_emitters, g_bj3_fx_particles, g_bj3_fx_drawn;
'''
    p.write_text(s); print('particle_stats: prelude')

h = root / 'generated/hot/n_82454FF0.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    b = '\tr18.u64 = REX_LOAD_D_U32(r30.u32, 4);\n'
    c = '\tctx.lr = 0x824555C0;\n'
    for x in (a, b, c):
        if s.count(x) != 1: sys.exit(f'particle_stats: anchor not found once: {x!r}')
    s = s.replace(a, a + '  ++g_bj3_fx_emitters;  // ' + MARK + '\n')
    s = s.replace(b, b + '\t++g_bj3_fx_particles;  // ' + MARK + '\n')
    s = s.replace(c, '\t++g_bj3_fx_drawn;  // ' + MARK + '\n' + c)
    h.write_text(s); print('particle_stats: native counters')

g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s = s.replace('void Bejeweled3ParticleUpdate(PPCContext& ctx, uint8_t* base) {',
                  'uint32_t g_bj3_fx_emitters, g_bj3_fx_particles, g_bj3_fx_drawn, g_bj3_fx_upd_run, g_bj3_fx_upd_skip;  // ' + MARK + '\n'
                  'void Bejeweled3ParticleUpdate(PPCContext& ctx, uint8_t* base) {', 1)
    s = s.replace('  if (sl.n++ % every != 0) return;  // this emitter\'s turn comes later; nothing changes now',
                  '  if (sl.n++ % every != 0) { ++g_bj3_fx_upd_skip; return; }  // this emitter\'s turn comes later; nothing changes now\n'
                  '  ++g_bj3_fx_upd_run;', 1)
    s = s.replace('  if (every == 1) {\n    sub_8245AAD8(ctx, base);', '  if (every == 1) {\n    ++g_bj3_fx_upd_run;\n    sub_8245AAD8(ctx, base);', 1)
    s += r'''
// bejeweled3-vita (apply_vita_particle_stats.py): the [particles] line, from the per-drawn-frame update hook.
void Bejeweled3ParticleStatsFrame() {
  static uint32_t frames = 0, pe = 0, pp = 0, pd = 0, pr = 0, ps = 0, max_p = 0, max_d = 0;
  const uint32_t e = g_bj3_fx_emitters - pe, p = g_bj3_fx_particles - pp, d = g_bj3_fx_drawn - pd;
  max_p = std::max(max_p, p);
  max_d = std::max(max_d, d);
  if (++frames < 300) {
    return;
  }
  REXLOG_INFO("[particles] per drawn frame over {} frames: emitter draws {:.1f}, particles walked {:.1f} (worst {}), "
              "drawn {:.1f} (worst {}); emitter updates run {:.1f}, skipped {:.1f}",
              frames, double(g_bj3_fx_emitters) / frames, double(g_bj3_fx_particles) / frames, max_p,
              double(g_bj3_fx_drawn) / frames, max_d, double(g_bj3_fx_upd_run) / frames,
              double(g_bj3_fx_upd_skip) / frames);
  g_bj3_fx_emitters = g_bj3_fx_particles = g_bj3_fx_drawn = g_bj3_fx_upd_run = g_bj3_fx_upd_skip = 0;
  frames = max_p = max_d = 0;
  pe = pp = pd = pr = ps = 0;
}
'''
    s = s.replace('  __imp__sub_8254EFD0(ctx, base);', '  Bejeweled3ParticleStatsFrame();  // ' + MARK + '\n  __imp__sub_8254EFD0(ctx, base);', 1)
    s = s.replace('REX_HOOK_RAW(sub_8254EFD0) {', 'void Bejeweled3ParticleStatsFrame();\nREX_HOOK_RAW(sub_8254EFD0) {', 1)
    g.write_text(s); print('particle_stats: report')
