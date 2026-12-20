#!/usr/bin/env python3
"""Particle effects of the board: the whole effect takes its turn, not only its particles (2026-12-19, NATIVE_REWRITE_PLAN.md).
After apply_vita_particle_rate.py. With 16 star gems the effect update 82467838 was 31 ms of an 87 ms frame, although only
its particles already ran on every Nth update (bejeweled3_particle_update_every): the walk through layers and emitters did not.
1. Bejeweled3ParticleUpdate (all other effects): the step is the number of updates really waited for, not always N. Two
   emitters on the same table slot used to run on every update with the N-fold step (37 % of the updates ran instead of 25 %).
2. Bejeweled3EffectUpdate (829D8660, the board's effect objects): the whole of 82467838 on every Nth update, the effect's
   clock, new particles and motion all scale with [effect+2880]. The first update always runs; the update counter +2812
   counts the skipped ones too (the recorded loops are timed by it). Effects start their turns apart from each other.
Off (1. stays): ux0:data/bejeweled3/noeffectturn.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_effect_turn.py'
todo = {}
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    def one(a, b):
        global s
        if s.count(a) != 1:
            sys.exit(f'effect_turn: {a!r} found {s.count(a)} times')
        s = s.replace(a, b)
    one('  if (every == 1) {\n    ++g_bj3_fx_upd_run;\n',
        f'  if (every == 1 || g_fx_whole_turn) {{  // {MARK}: the whole effect already waited for its turn\n    ++g_bj3_fx_upd_run;\n')
    one('  if (sl.key != key) { sl.key = key; sl.n = 0; }\n'
        "  if (sl.n++ % every != 0) { ++g_bj3_fx_upd_skip; return; }  // this emitter's turn comes later; nothing changes now\n",
        f'  if (sl.key != key) {{ sl.key = key; sl.n = every - 1; }}  // {MARK}: a new one runs now, with a single step\n'
        "  if (++sl.n < every) { ++g_bj3_fx_upd_skip; return; }  // this emitter's turn comes later; nothing changes now\n"
        '  const uint32_t steps = sl.fresh ? every : 1;\n  sl.fresh = true;\n  sl.n = 0;\n')
    one('  struct Slot { uint32_t key; uint32_t n; };\n  static Slot table[512];\n',
        '  struct Slot { uint32_t key; uint32_t n; bool fresh; };\n  static Slot table[512];\n')
    one('sl.n = every - 1; }', 'sl.n = every - 1; sl.fresh = false; }')
    one('  r *= float(every);\n', '  r *= float(steps);\n')
    one('void Bejeweled3ParticleUpdate(PPCContext& ctx, uint8_t* base) {\n',
        f'static bool g_fx_whole_turn = false;  // {MARK}\nvoid Bejeweled3ParticleUpdate(PPCContext& ctx, uint8_t* base) {{\n')
    s += f'''
// {MARK}: the board's effect objects, the whole effect on every Nth update
extern "C" REX_FUNC(sub_82467838);
void Bejeweled3EffectUpdate(PPCContext& ctx, uint8_t* base) {{
  static const bool off = [] {{ std::FILE* f = std::fopen("ux0:data/bejeweled3/noeffectturn.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }}();
  static const uint32_t every = uint32_t(std::clamp<int32_t>(REXCVAR_GET(bejeweled3_particle_update_every), 1, 8));
  const uint32_t fx = ctx.r3.u32;
  auto word = [&](uint32_t at) {{ uint32_t v; std::memcpy(&v, ::rex::memory::GuestPtr(base, fx + at), 4); return __builtin_bswap32(v); }};
  auto put = [&](uint32_t at, uint32_t v) {{ v = __builtin_bswap32(v); std::memcpy(::rex::memory::GuestPtr(base, fx + at), &v, 4); }};
  if (off || every == 1) {{ sub_82467838(ctx, base); return; }}
  struct Turn {{ uint32_t fx, waited, wait; }};
  static Turn table[1024];
  static uint32_t started = 0;
  Turn& t = table[(fx * 2654435761u) >> 22];
  if (t.fx != fx || word(2816) == 0) {{  // a new effect (its clock stands at 0), or another one had this place: run now, one step
    t = {{fx, 0, 1 + started++ % every}};
    sub_82467838(ctx, base);
    return;
  }}
  if (++t.waited < t.wait) {{
    if (int32_t(word(2796)) <= 0) put(2812, word(2812) + 1);
    return;
  }}
  const uint32_t rate = word(2880);
  float r;
  std::memcpy(&r, &rate, 4);
  r *= float(t.waited);
  uint32_t scaled;
  std::memcpy(&scaled, &r, 4);
  t.waited = 0;
  t.wait = every;
  put(2880, scaled);
  g_fx_whole_turn = true;
  sub_82467838(ctx, base);
  g_fx_whole_turn = false;
  put(2880, rate);
}}
'''
    todo[g] = s
h = root / 'generated/hot/n_829D8660.h'
s = h.read_text()
if MARK not in s:
    a = ' sub_82467838(ctx, base); BEJEWELED3_SYNC_IN();'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'effect_turn: call found {s.count(a)} times')
    s = s.replace(a, ' Bejeweled3EffectUpdate(ctx, base); BEJEWELED3_SYNC_IN();')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\nvoid Bejeweled3EffectUpdate(PPCContext& ctx, uint8_t* base);  // {MARK}\n', 1)
for p, s in todo.items():
    p.write_text(s)
    print('effect_turn:', p.name)
