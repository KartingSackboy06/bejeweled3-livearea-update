// bejeweled3-vita (apply_vita_fxstep_native.py, 2026-12-18): one emitter's particles, one step.
//   sub_8245AAD8  (effect r3, layer r4, emitter r5, particle list r6)
// The common path only: age, picture frame, random motion, weight, speed, place, spin, end of life. A list with something
// rarer runs the game's code: force fields in the layer, kept-alive particles, colours taken from a picture.
// 2026-12-19: layers with deflectors (lines that particles bounce off) too: 18 % of the particles when power gems go off.
// The game looks up to 15 curves per particle. Here the ones that depend on the effect's time are worked out once per particle
// kind, and a curve with a single key is a constant.
// Off: ux0:data/bejeweled3/nofxs.txt. Check: fxscheck.txt works every list out first, runs the game's code and compares.
#pragma once
#include <cmath>
#include <vector>
#include "bj3_fxdraw_native.h"

REX_EXTERN(sub_8245AAD8);
REX_EXTERN(sub_8245A658);
REX_EXTERN(sub_82451EF0);
REX_EXTERN(sub_82454730);
void Bejeweled3FxRandPm1(PPCContext& ctx, uint8_t* base);  // apply_vita_particle_rng.py
void Bejeweled3FxRand01(PPCContext& ctx, uint8_t* base);
uint32_t Bj3FxRandState(const uint32_t* set);              // the generator's state; set it first when given
void Bj3FxStepReport(uint64_t lists, uint64_t particles, uint64_t bad, uint64_t skipped, const char* what, uint32_t flags, float want, float got);

namespace bejeweled3::fxstep {
using fxdraw::Curve;
using fxdraw::F;
using fxdraw::I;
using fxdraw::SetF;

inline bool Exists(const char* path) {
  if (std::FILE* f = std::fopen(path, "rb")) { std::fclose(f); return true; }
  return false;
}
inline bool On() {
  static const bool on = !Exists("ux0:data/bejeweled3/nofxs.txt");
  return on;
}
inline bool CheckOn() {
  static const bool on = Exists("ux0:data/bejeweled3/fxscheck.txt");
  return on;
}

inline bool s_original = false;  // the check is running the game's code

// A curve over a particle's life. The game keeps the last time and value in the curve; a pair that stays there remains right,
// so nothing is stored here.
struct LifeCurve {
  uint32_t at = 0;
  bool constant = false;
  float value = 0.0f;
  void Set(uint8_t* base, uint32_t c) {
    at = c;
    const uint32_t keys = REX_LOAD_U32(c + 16);
    constant = REX_LOAD_U32(c + 20) - keys == 8;
    if (constant) value = F(base, keys + 4);
  }
  float At(PPCContext& ctx, uint8_t* base, float life, float empty) const {
    return constant ? value : Curve(ctx, base, at, life, empty);
  }
};

// What all particles of one kind share in this step.
struct Kind {
  uint32_t type = 0, def = 0;
  bool ready = false, angle_from_motion = false, no_spin = false;
  int32_t frames = 0, frame_time = 0;
  float random, weight, spin;                 // the emitter's value over the effect's time
  float random_kind, weight_kind, spin_kind;  // the kind's value; each particle adds its own variation
  LifeCurve random_life, weight_life, speed_life, spin_life;
};

// A deflector that is switched on, and its lines (from a to b; n: the unit normal times its thickness goes on top, per particle).
struct Wall { float bounce, hits, nx, ny, tx, ty; fxdraw::Point a, b; };
inline std::vector<Wall> s_walls;

struct Step {
  uint32_t layer = 0;
  bool deflect = false;
  uint32_t effect, emitter, def, list, images;
  bool super, own;  // list +12: particles that carry emitters; +13: their values come from the kind, not from the emitter
  bool random;
  float time, tick, fps, half, weight_scale, weight_unit, spin_unit, random_unit, empty;
  float still, shortest;
  bool loops;
};

inline bool DeflectOn() {
  static const bool on = !Exists("ux0:data/bejeweled3/nofxdefl.txt");
  return on;
}
// Only lists of plain particles.
inline bool Plain(uint8_t* base, uint32_t layer, uint32_t list) {
  const uint32_t l = REX_LOAD_U32(layer);
  if (int32_t(REX_LOAD_U32(l + 80) - REX_LOAD_U32(l + 76)) >= 596) return false;
  const bool deflectors = int32_t(REX_LOAD_U32(l + 48) - REX_LOAD_U32(l + 44)) >= 296;
  if (deflectors && (REX_LOAD_U8(list + 12) || !DeflectOn())) return false;  // particles that carry emitters: the game's code
  uint32_t last = 0;
  for (uint32_t p = REX_LOAD_U32(list); p; p = REX_LOAD_U32(p + 4)) {
    const uint32_t d = REX_LOAD_U32(p + 8);
    if (d == last) continue;
    if (!d) {
      if (!REX_LOAD_U8(list + 12)) return false;
      continue;
    }
    if (REX_LOAD_U8(d + 2174) || REX_LOAD_U8(d + 2206) || REX_LOAD_U8(d + 2207) || REX_LOAD_U8(d + 2208) || REX_LOAD_U8(d + 2209)) return false;
    last = d;
  }
  return true;
}

inline void Prepare(uint8_t* base, uint32_t effect, uint32_t emitter, uint32_t list, Step& s) {
  s.effect = effect;
  s.emitter = emitter;
  s.def = REX_LOAD_U32(emitter + 32);
  s.list = list;
  s.super = REX_LOAD_U8(list + 12) != 0;
  s.own = REX_LOAD_U8(list + 13) != 0;
  s.random = REX_LOAD_U8(effect + 2820) != 0;
  s.images = REX_LOAD_U32(REX_LOAD_U32(effect + 2760) + 20);
  s.time = F(base, effect + 2816);
  s.half = F(base, 0x820007B0u);
  s.tick = F(base, 0x820014F0u) / (s.half / F(base, effect + 2880));
  s.fps = float(I(base, effect + 2728));
  s.weight_scale = (s.fps - s.half) * F(base, 0x82060000u - 16676) + 1.0f;
  s.weight_unit = s.super ? F(base, 0x82002F90u) : s.half;
  s.spin_unit = s.super ? F(base, 0x82060000u - 16680) : F(base, 0x82060000u - 19760);
  s.random_unit = s.super ? F(base, 0x82010000u - 28888) : 1.0f;
  s.empty = s.super ? 1.0f : 0.0f;
  s.still = F(base, 0x82060000u - 16684);
  s.shortest = F(base, 0x82060000u - 16688);
  s.loops = REX_LOAD_U8(emitter + 36) != 0 || REX_LOAD_U8(s.def + 52) != 0;
}

inline void PrepareKind(PPCContext& ctx, uint8_t* base, const Step& s, uint32_t type, uint32_t def, Kind& k) {
  k.type = type;
  k.def = def;
  k.ready = true;
  auto now = [&](uint32_t own, uint32_t from_emitter) { return Curve(ctx, base, s.own ? type + own : s.def + from_emitter, s.time, 0.0f); };
  k.random = s.random ? now(1168, 600) : 0.0f;
  k.weight = now(1016, 448);
  k.spin = now(1092, 524);
  const uint32_t at = s.super ? type : def;
  auto kind = [&](uint32_t of_super, uint32_t of_plain) { return Curve(ctx, base, at + (s.super ? of_super : of_plain), s.time, 0.0f); };
  k.random_kind = s.random ? kind(408, 492) : 0.0f;
  k.weight_kind = kind(256, 340);
  k.spin_kind = kind(332, 416);
  k.random_life.Set(base, at + (s.super ? 2992 : 1556));
  k.weight_life.Set(base, at + (s.super ? 2840 : 1404));
  k.speed_life.Set(base, at + (s.super ? 2764 : 1328));
  k.spin_life.Set(base, at + (s.super ? 2916 : 1480));
  k.no_spin = !s.super && REX_LOAD_U8(def + 2220);
  k.angle_from_motion = k.no_spin && REX_LOAD_U8(def + 2219);
  k.frames = 0;
  if (def) {
    k.frames = I(base, REX_LOAD_U32(s.images + 4 * REX_LOAD_U32(def + 32)) + 56);
    k.frame_time = I(base, def + 2180);
  }
}

struct Particle { float age, life, vx, vy, x, y, angle; int32_t frame; bool dead, skipped; };

// The lines of the layer's deflectors that are on now (sub_82451560: the last key at or before the time).
inline void Walls(PPCContext& ctx, uint8_t* base, Step& s) {
  s_walls.clear();
  const uint32_t l = REX_LOAD_U32(s.layer), end = REX_LOAD_U32(l + 48);
  s.deflect = int32_t(end - REX_LOAD_U32(l + 44)) >= 296;
  if (!s.deflect) return;
  const float ox = F(base, s.effect + 2932), oy = F(base, s.effect + 2944), on = F(base, 0x82060000u - 19644);
  for (uint32_t d = REX_LOAD_U32(l + 44); d < end; d += 296) {
    float v = 0.0f;
    const uint32_t keys = REX_LOAD_U32(d + 128);
    for (int32_t i = (int32_t(REX_LOAD_U32(d + 132) - keys) >> 3) - 1; i >= 0; --i)
      if (s.time >= F(base, keys + 8 * i)) { v = F(base, keys + 8 * i + 4); break; }
    if (v < on) continue;
    const uint32_t points = REX_LOAD_U32(d + 280);
    const int32_t n = int32_t(REX_LOAD_U32(d + 284) - points) >> 3;
    for (int32_t i = 1; i < n; ++i) {
      Wall w;
      w.a = {F(base, points + 8 * i - 8) - ox, F(base, points + 8 * i - 4) - oy};
      w.b = {F(base, points + 8 * i) - ox, F(base, points + 8 * i + 4) - oy};
      float dx = w.b.x - w.a.x, dy = w.b.y - w.a.y;
      const float len = std::sqrt(dx * dx + dy * dy);
      if (len != 0.0f) { const float r = 1.0f / len; dx *= r; dy *= r; }
      w.nx = -dy;
      w.ny = dx;
      const float thick = F(base, d + 36);
      w.tx = thick * w.nx;
      w.ty = thick * w.ny;
      w.bounce = F(base, d + 28);
      w.hits = F(base, d + 32);
      s_walls.push_back(w);
    }
  }
}
inline bool Crosses(fxdraw::Point p, fxdraw::Point q, fxdraw::Point a, fxdraw::Point b) {  // sub_82451418
  const float px = q.x - p.x, py = q.y - p.y, wx = b.x - a.x, wy = b.y - a.y;
  const float den = wy * px - py * wx;
  if (den == 0.0f) return false;
  const double r = 1.0 / double(den);
  const float ex = p.x - a.x, ey = p.y - a.y;
  const double t = double(ey * wx - wy * ex) * r;
  if (t < 0.0 || t > 1.0) return false;
  const double u = double(ey * px - py * ex) * r;
  return !(u < 0.0 || u > 1.0);
}
// sub_82454730: the particle's matrix, where it stands.
inline void Place(PPCContext& ctx, uint8_t* base, const Step& s, fxdraw::Emitter& e, uint32_t p, uint32_t type, uint32_t def) {
  const uint32_t images = REX_LOAD_U32(s.images + 4 * REX_LOAD_U32(def + 32)), cells = REX_LOAD_U32(images + 28);
  const bool single = int32_t(REX_LOAD_U32(images + 32) - cells) / 12 != 0;
  const uint32_t ref = REX_LOAD_U32(single ? cells + 12 * REX_LOAD_U32(p + 168) : images + 44), image = ref ? REX_LOAD_U32(ref) : 0;
  int32_t w = 0, h = 0;
  if (image) {
    w = I(base, image + 44);
    h = I(base, image + 48);
    if (!single) {
      const int32_t cols = I(base, image + 56), rows = I(base, image + 52), cut = REX_LOAD_U8(images + 60) ? 2 : 0;
      w = cols ? w / cols - cut : 0;
      h = rows ? h / rows - cut : 0;
    }
  }
  if (w && h) { e.Transform(p, def, type, w, h); return; }
  ctx.r3.u64 = s.effect; ctx.r4.u64 = s.layer; ctx.r5.u64 = s.emitter; ctx.r6.u64 = type; ctx.r7.u64 = def; ctx.r8.u64 = s.list; ctx.r9.u64 = p;
  sub_82454730(ctx, base);
}

// What becomes of one particle; nothing is stored in it yet.
inline Particle Work(PPCContext& ctx, uint8_t* base, const Step& s, const Kind& k, uint32_t p, const float* rnd, fxdraw::Emitter* e) {
  Particle r{};
  r.age = F(base, p + 176) + s.tick;
  const float whole = F(base, p + 180);
  r.life = r.age / whole;
  if (!(r.life < s.still && whole > s.shortest && s.loops)) {
    // the end of its life; one that still has emitters running stays, without moving
    r.skipped = s.super && REX_LOAD_U32(p + 212) != 0;
    r.dead = !r.skipped;
    return r;
  }
  r.frame = I(base, p + 168);
  if (k.def && k.frames) {
    const int32_t first = I(base, p + 124);
    r.frame = (k.frame_time == -1 ? first : int32_t(s.fps * r.age / float(k.frame_time + 1)) + first) % k.frames;
  }
  r.vx = F(base, p + 56);
  r.vy = F(base, p + 60);
  if (s.random) {
    float a = k.random_life.At(ctx, base, r.life, s.empty) * (k.random_kind + F(base, p + 92)) * k.random;
    if (a < 0.0f) a = 0.0f;
    a *= s.random_unit;
    r.vx += a * rnd[0];
    r.vy += a * rnd[1];
  }
  const float w = (k.weight_life.At(ctx, base, r.life, s.empty) - 1.0f) * (k.weight_kind + F(base, p + 84)) * k.weight * s.weight_unit;
  r.vy += s.weight_scale * w * s.tick;
  const float speed = k.speed_life.At(ctx, base, r.life, s.empty);
  const float dx = speed * (s.tick * r.vx), dy = speed * (r.vy * s.tick);
  r.x = F(base, p + 24) + dx;
  r.y = F(base, p + 28) + dy;
  if (s.deflect && F(base, p + 176) != 0.0f) {  // not in its first step
    const fxdraw::Point from{F(base, p + 136), F(base, p + 148)};
    const float x = F(base, p + 24), y = F(base, p + 28);
    SetF(base, p + 184, r.life);
    REX_STORE_U32(p + 168, uint32_t(r.frame));
    SetF(base, p + 24, r.x);
    SetF(base, p + 28, r.y);
    Place(ctx, base, s, *e, p, k.type, k.def);
    fxdraw::Point to{F(base, p + 136), F(base, p + 148)};
    const float off = F(base, p + 172);
    for (const Wall& w : s_walls) {
      const float tx = w.tx * off, ty = w.ty * off;
      if (!Crosses(from, to, {w.a.x + tx, w.a.y + ty}, {w.b.x + tx, w.b.y + ty})) continue;
      ctx.r3.u64 = s.effect;
      Bejeweled3FxRand01(ctx, base);
      if (float(ctx.f1.f64) > w.hits) continue;
      const float share = Curve(ctx, base, s.own ? k.type + 1244 : s.def + 676, s.time, 0.0f);
      const float kind = Curve(ctx, base, k.def + 568, s.time, 0.0f) + F(base, p + 96);
      const float bounce = Curve(ctx, base, k.def + 1632, r.life, 0.0f) * share * kind * w.bounce;
      const float dot = dx * w.nx + dy * w.ny;
      const float rx = dx - w.nx * 2.0f * dot, ry = dy - w.ny * 2.0f * dot;
      const float slope = std::fabs(ry / rx), steep = slope > 1.0f ? 1.0f : slope;
      r.vx = rx * s.half;
      r.vy = (std::pow(bounce, 0.5f) * steep + (1.0f - steep)) * ry * s.half;
      if (bounce > F(base, 0x82010000u - 24016)) {  // back to where it was
        r.x = x;
        r.y = y;
        SetF(base, p + 24, x);
        SetF(base, p + 28, y);
      }
      Place(ctx, base, s, *e, p, k.type, k.def);
      to = {F(base, p + 136), F(base, p + 148)};
    }
  }
  r.angle = F(base, p + 64);
  if (k.angle_from_motion) {
    r.angle = -std::atan2(dy, dx) - float(I(base, k.def + 2224)) * F(base, 0x82060000u - 19760);
  } else if (!k.no_spin) {
    r.angle += -((k.spin_life.At(ctx, base, r.life, s.empty) - 1.0f) * k.spin * (k.spin_kind + F(base, p + 88))) * s.tick * s.spin_unit;
  }
  return r;
}

// Two products of two numbers from -1 to 1 (the game's order), only for a particle that lives on.
inline void Randoms(PPCContext& ctx, uint8_t* base, const Step& s, float* rnd) {
  if (!s.random) return;
  ctx.r3.u64 = s.effect;
  for (int i = 0; i < 2; ++i) {
    Bejeweled3FxRandPm1(ctx, base);
    rnd[i] = float(ctx.f1.f64);
    Bejeweled3FxRandPm1(ctx, base);
    rnd[i] *= float(ctx.f1.f64);
  }
}
inline bool LivesOn(uint8_t* base, const Step& s, uint32_t p) {
  const float whole = F(base, p + 180);
  return (F(base, p + 176) + s.tick) / whole < s.still && whole > s.shortest && s.loops;
}

inline void Remove(PPCContext& ctx, uint8_t* base, const Step& s, uint32_t p) {
  ctx.r3.u64 = s.effect + (s.super ? 2844 : 2824);
  ctx.r4.u64 = p;
  ctx.lr = 0x8245BBB4u;
  if (s.super) sub_8245A658(ctx, base); else sub_82451EF0(ctx, base);
  const uint32_t prev = REX_LOAD_U32(p), next = REX_LOAD_U32(p + 4);
  if (prev) REX_STORE_U32(prev + 4, next);
  if (next) REX_STORE_U32(next, prev);
  if (REX_LOAD_U32(s.list) == p) REX_STORE_U32(s.list, next);
  if (REX_LOAD_U32(s.list + 4) == p) REX_STORE_U32(s.list + 4, prev);
  REX_STORE_U32(s.list + 8, REX_LOAD_U32(s.list + 8) - 1);
}

inline const Kind& KindOf(PPCContext& ctx, uint8_t* base, const Step& s, uint32_t p, Kind& k) {
  const uint32_t type = REX_LOAD_U32(p + 12), def = REX_LOAD_U32(p + 8);
  if (!k.ready || k.type != type || k.def != def) PrepareKind(ctx, base, s, type, def, k);
  return k;
}

// What the particle's matrix needs, and a stack frame of our own for the game's functions it calls.
struct Frame {
  PPCContext& ctx;
  uint32_t sp;
  fxdraw::Emitter e;
  Frame(PPCContext& c, uint8_t* base, const Step& s)
      : ctx(c), sp(c.r1.u32), e{c, base, s.effect, 0, s.layer, s.emitter, s.list, (c.r1.u32 - 256) & ~15u, false} {
    e.now = s.time;
    e.def = s.def;
    e.shared = s.own;
    if (!s.deflect) return;
    REX_STORE_U32(e.frame, sp);
    ctx.r1.u32 = e.frame;
  }
  ~Frame() { ctx.r1.u32 = sp; }
};

inline void Run(PPCContext& ctx, uint8_t* base, const Step& s) {
  const uint64_t lr = ctx.lr;
  Frame f(ctx, base, s);
  Kind kind;
  for (uint32_t p = REX_LOAD_U32(s.list), next; p; p = next) {
    next = REX_LOAD_U32(p + 4);
    if (next) __builtin_prefetch(REX_RAW_ADDR(next));
    const Kind& k = KindOf(ctx, base, s, p, kind);
    float rnd[2] = {0.0f, 0.0f};
    if (s.random && LivesOn(base, s, p)) Randoms(ctx, base, s, rnd);
    const Particle r = Work(ctx, base, s, k, p, rnd, &f.e);
    SetF(base, p + 176, r.age);
    SetF(base, p + 184, r.life);
    if (r.skipped) continue;
    if (r.dead) {
      Remove(ctx, base, s, p);
      continue;
    }
    REX_STORE_U32(p + 168, uint32_t(r.frame));
    SetF(base, p + 56, r.vx);
    SetF(base, p + 60, r.vy);
    SetF(base, p + 24, r.x);
    SetF(base, p + 28, r.y);
    SetF(base, p + 64, r.angle);
  }
  ctx.lr = lr;
}

// --- check mode (main thread) ---
inline uint64_t s_lists = 0, s_particles = 0, s_bad = 0, s_skipped = 0;
inline void Check(PPCContext& ctx, uint8_t* base, const Step& s, uint32_t layer) {
  struct Expected { uint32_t p; Particle r; fxdraw::Point at; };
  static std::vector<Expected> want;
  want.clear();
  const uint64_t lr = ctx.lr;
  const uint32_t state = Bj3FxRandState(nullptr);
  const uint32_t flags = (s.super ? 1 : 0) | (s.own ? 2 : 0) | (s.random ? 4 : 0) | (s.deflect ? 8 : 0);
  Kind kind;
  {
  Frame f(ctx, base, s);
  fxdraw::s_dry = true;  // the curves keep what the game stored in them
  for (uint32_t p = REX_LOAD_U32(s.list); p; p = REX_LOAD_U32(p + 4)) {
    const Kind& k = KindOf(ctx, base, s, p, kind);
    float rnd[2] = {0.0f, 0.0f};
    if (LivesOn(base, s, p)) Randoms(ctx, base, s, rnd);
    uint8_t before[196];
    std::memcpy(before, REX_RAW_ADDR(p), 196);
    Expected x{p, Work(ctx, base, s, k, p, rnd, &f.e), {F(base, p + 136), F(base, p + 148)}};
    want.push_back(x);
    std::memcpy(REX_RAW_ADDR(p), before, 196);
  }
  }
  fxdraw::s_dry = false;
  const uint32_t after = Bj3FxRandState(&state);
  ctx.r3.u64 = s.effect; ctx.r4.u64 = layer; ctx.r5.u64 = s.emitter; ctx.r6.u64 = s.list;
  ctx.lr = lr;
  s_original = true;
  sub_8245AAD8(ctx, base);
  s_original = false;
  ++s_lists;
  auto bad = [&](const char* what, float w, float g) { if (++s_bad <= 30) Bj3FxStepReport(s_lists, s_particles, s_bad, s_skipped, what, flags, w, g); };
  if (Bj3FxRandState(nullptr) != after) bad("random numbers used", 0.0f, 0.0f);
  uint32_t at = REX_LOAD_U32(s.list), left = 0;
  for (const Expected& e : want) {
    ++s_particles;
    if (e.r.dead) continue;  // must be gone: the list below then goes on with the next one
    if (at != e.p) { bad("who is left", float(want.size()), float(left)); return; }
    at = REX_LOAD_U32(at + 4);
    ++left;
    auto same = [&](const char* what, uint32_t offset, float g) {
      const float w = F(base, e.p + offset);
      if (w == g || (w != w && g != g) || std::fabs(w - g) <= 1e-4f * std::fmax(1.0f, std::fabs(w))) return;
      bad(what, w, g);
    };
    same("age", 176, e.r.age);
    same("life", 184, e.r.life);
    if (e.r.skipped) continue;
    if (I(base, e.p + 168) != e.r.frame) bad("picture frame", float(I(base, e.p + 168)), float(e.r.frame));
    same("speed x", 56, e.r.vx);
    same("speed y", 60, e.r.vy);
    same("place x", 24, e.r.x);
    same("place y", 28, e.r.y);
    same("angle", 64, e.r.angle);
    if (s.deflect) { same("stands x", 136, e.at.x); same("stands y", 148, e.at.y); }
  }
  if (at) bad("one more left", 0.0f, 1.0f);
  if (s_lists % 250 == 0) Bj3FxStepReport(s_lists, s_particles, s_bad, s_skipped, nullptr, 0, 0.0f, 0.0f);
}

inline bool Hook(PPCContext& ctx, uint8_t* base) {  // sub_8245AAD8
  if (s_original || !On()) return false;
  const uint32_t effect = ctx.r3.u32, layer = ctx.r4.u32, emitter = ctx.r5.u32, list = ctx.r6.u32;
  if (!REX_LOAD_U32(list)) return true;  // no particles: the game's code does nothing either
  if (!Plain(base, layer, list)) {
    ++s_skipped;
    return false;
  }
  Step s;
  Prepare(base, effect, emitter, list, s);
  s.layer = layer;
  Walls(ctx, base, s);
  if (CheckOn()) Check(ctx, base, s, layer); else Run(ctx, base, s);
  return true;
}
}  // namespace bejeweled3::fxstep
