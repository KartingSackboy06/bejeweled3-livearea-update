// bejeweled3-vita (apply_vita_hyper_native.py, 2026-12-18): effect values by name without strings, and the hyperspace gem.
//   sub_8256C150  effect->SetValue(this r3, name r4 = std::string, floats r5, count r6)
//   sub_829BA9C8  the transition's 3D gem (transition r3, graphics r4, gem r5): ten values by name, two passes
//   in sub_829B9AA8  one gem's step along its path (position, turn, scale, place on the screen, distance to the camera);
//                 the camera matrices are worked out once per update instead of once per gem
// Same calls, values and order as the game's; the recompiled gem builds a std::string for every name (a heap block for
// the eight names of 16 characters or more), for every gem of every frame.
// Off: ux0:data/bejeweled3/nohyp.txt (the gem), noname.txt (SetValue). Checks: namecheck.txt compares every SetValue with
// the recompiled body; hypcheck.txt runs the recompiled gem for the first 4000 gems and compares the values and matrices.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include "bj3_effect_native.h"

REX_EXTERN(__imp__sub_8256C150);
REX_EXTERN(__imp__sub_829BA9C8);
REX_EXTERN(sub_8256C0D8);
REX_EXTERN(sub_8231A498);
REX_EXTERN(sub_8240F188);
REX_EXTERN(sub_8240F248);
REX_EXTERN(sub_822DD8D8);
REX_EXTERN(sub_8240A6A0);
REX_EXTERN(sub_8256B798);
REX_EXTERN(sub_8256BB88);
REX_EXTERN(sub_8256BB30);
REX_EXTERN(sub_8256C1A8);
REX_EXTERN(sub_8256BC48);
REX_EXTERN(sub_8240A648);
REX_EXTERN(sub_8240A350);
REX_EXTERN(sub_8240A468);
REX_EXTERN(sub_8240A4D0);
REX_EXTERN(sub_82539148);
REX_EXTERN(sub_8240A2F8);
REX_EXTERN(sub_8240A3A8);
REX_EXTERN(sub_8240A400);
REX_EXTERN(sub_8240A050);
REX_EXTERN(sub_82420BD8);
REX_EXTERN(sub_822DB490);
void Bj3SetCheckReport(uint64_t calls, uint64_t bad);
void Bj3HyperCheckReport(uint64_t gems, uint64_t bad, const char* what, uint32_t want, uint32_t got);

namespace bejeweled3::effect {
inline float RF(uint8_t* base, uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline uint32_t Be(float f) { uint32_t v; std::memcpy(&v, &f, 4); return __builtin_bswap32(v); }

inline uint32_t FindName(uint8_t* base, uint32_t map, const uint8_t* key, uint32_t n) {
  uint32_t node = REX_LOAD_U32(REX_LOAD_U32(map + 4) + 4);
  while (!REX_LOAD_U8(node + 57)) {
    uint32_t m = 0;
    const uint8_t* k = Str(base, node + 12, m);
    const int c = Compare(k, m, key, n);
    if (c == 0) return node + 40;
    node = REX_LOAD_U32(node + (c < 0 ? 8 : 0));
  }
  return 0;
}

// The stored vector of a value that already has its size (count rounded up to 4, the rest filled as sub_82561AD8 does).
inline bool Store(uint8_t* base, uint32_t vec, const void* be, uint32_t count) {
  if (!vec) return false;
  const uint32_t begin = REX_LOAD_U32(vec), full = (count + 3) & ~3u;
  if (!count || !begin || REX_LOAD_U32(vec + 4) - begin != full * 4) return false;
  std::memcpy(REX_RAW_ADDR(begin), be, count * 4);
  if (full != count) {
    const uint32_t fill = REX_LOAD_U32(0x820007B4u);
    for (uint32_t i = count; i < full; ++i) REX_STORE_U32(begin + 4 * i, fill);
  }
  return true;
}

inline bool HookSet(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t self = ctx.r3.u32, from = ctx.r5.u32, count = ctx.r6.u32;
  if (count > 256) return false;
  uint32_t n = 0;
  const uint8_t* key = Str(base, ctx.r4.u32, n);
  const uint32_t vec = FindName(base, self + 12, key, n);
  if (!vec) return false;
  if (Check()) {
    static uint64_t calls = 0, bad = 0;
    const uint32_t begin = REX_LOAD_U32(vec), full = ((count + 3) & ~3u) * 4;
    const bool native = Store(base, vec, REX_RAW_ADDR(from), count);
    uint8_t mine[1024 + 16];
    if (native) std::memcpy(mine, REX_RAW_ADDR(begin), full);
    __imp__sub_8256C150(ctx, base);
    if (native) {
      ++calls;
      if (REX_LOAD_U32(vec) != begin || REX_LOAD_U32(vec + 4) - begin != full ||
          std::memcmp(mine, REX_RAW_ADDR(begin), full) != 0) {
        if (++bad <= 20) Bj3SetCheckReport(calls, bad);
      }
      if (calls % 20000 == 0) Bj3SetCheckReport(calls, bad);
    }
    return true;
  }
  if (!Store(base, vec, REX_RAW_ADDR(from), count)) return false;
  const uint32_t pass = REX_LOAD_U32(self + 60);
  if (REX_LOAD_U32(self + 64) && pass) {  // inside a pass: send it on, as the game does
    const uint64_t lr = ctx.lr;
    ctx.r3.u64 = pass;
    ctx.lr = 0x8256C19Cu;
    sub_8256C0D8(ctx, base);
    ctx.lr = lr;
  }
  return true;
}
}  // namespace bejeweled3::effect

namespace bejeweled3::hyper {
using effect::Be;
using effect::RF;
constexpr uint32_t kEffectVtable = 0x820720F4u, kConst = 0x82277660u, kColours = 0x82B0FDB8u, kLightOffsets = 0x82B10048u;

inline thread_local bool t_original = false;  // the check is running the recompiled gem

struct Value { const char* name; uint32_t len, count; uint32_t be[4]; };
struct Gem {
  Value v[10];
  uint32_t enlarged[15];  // the gem's transform with its scale grown, guest byte order
  float fade, fade_first;
};

inline bool On() {
  static const bool on = !effect::Exists("ux0:data/bejeweled3/nohyp.txt");
  return on;
}
inline bool CheckOn() {
  static const bool on = effect::Exists("ux0:data/bejeweled3/hypcheck.txt");
  return on;
}

inline void Compute(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t gem, uint32_t type, Gem& g) {
  auto set = [&](int i, const char* name, uint32_t len, uint32_t count) { g.v[i].name = name; g.v[i].len = len; g.v[i].count = count; };
  auto copy = [&](int i, uint32_t from) { std::memcpy(g.v[i].be, REX_RAW_ADDR(from), g.v[i].count * 4); };
  const float one = RF(base, kConst + 4), half = RF(base, kConst + 288);
  set(0, "cameraPosition", 14, 4);
  g.v[0].be[0] = Be(RF(base, self + 8200));
  g.v[0].be[1] = Be(RF(base, self + 8204));
  g.v[0].be[2] = Be(RF(base, self + 8208) * RF(base, kConst + 220));
  g.v[0].be[3] = Be(one);
  set(1, "ambientLightColor", 17, 4); copy(1, kColours + 364);
  set(2, "diffuseLightColor", 17, 4); copy(2, kColours + 380);
  set(3, "specularLightColor", 18, 4); copy(3, kColours + 396);
  set(4, "lightPosition", 13, 4);
  for (uint32_t i = 0; i < 3; ++i)
    g.v[4].be[i] = Be(RF(base, gem + 12 + 4 * i) + RF(base, kLightOffsets + 12 * type + 4 * i));
  g.v[4].be[3] = Be(one);
  set(5, "ambientMaterialColor", 20, 4); copy(5, kColours + 52 * type);
  set(6, "diffuseMaterialColor", 20, 4); copy(6, kColours + 52 * type + 16);
  set(7, "specularMaterialColor", 21, 4); copy(7, kColours + 52 * type + 32);
  set(8, "specularPower", 13, 1); g.v[8].be[0] = Be(RF(base, kColours + 52 * type + 48));
  float k = RF(base, gem + 104) * RF(base, kConst + 1804);
  if (!(k < one)) k = one;
  else if (!(k > half)) k = half;
  k = float(double(k) * double(RF(base, kConst + 496)) + double(RF(base, kConst + 1824)));
  std::memcpy(g.enlarged, REX_RAW_ADDR(gem + 12), 60);
  for (uint32_t i = 12; i < 15; ++i) g.enlarged[i] = Be(RF(base, gem + 12 + 4 * i) * k);
  g.fade = RF(base, self + 9264);
  g.fade_first = g.fade;
  if (REX_LOAD_U32(self + 172) == 2) {
    ctx.r3.u64 = self + 9144;
    ctx.lr = 0x829BB018u;
    sub_82420BD8(ctx, base);
    g.fade_first = one - float(ctx.f1.f64);
  }
  set(9, "globalFade", 10, 1); g.v[9].be[0] = Be(g.fade);
}

inline void Call(PPCContext& ctx, uint8_t* base, PPCFunc* f, uint32_t a, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0,
                 uint32_t e = 0) {
  ctx.r3.u64 = a; ctx.r4.u64 = b; ctx.r5.u64 = c; ctx.r6.u64 = d; ctx.r7.u64 = e;
  ctx.lr = 0x829BB2B8u;
  f(ctx, base);
}

// The values must be there with their sizes (the first gem of an effect runs the game's own code).
inline bool Ready(uint8_t* base, uint32_t fx, const Gem& g, uint32_t* vec) {
  if (REX_LOAD_U32(fx) != kEffectVtable || REX_LOAD_U32(fx + 64) != 0) return false;
  for (int i = 0; i < 10; ++i) {
    vec[i] = effect::FindName(base, fx + 12, reinterpret_cast<const uint8_t*>(g.v[i].name), g.v[i].len);
    if (!vec[i]) return false;
    const uint32_t begin = REX_LOAD_U32(vec[i]);
    if (!begin || REX_LOAD_U32(vec[i] + 4) - begin != 16) return false;
  }
  return true;
}

inline bool HookGem(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  static uint64_t checked = 0, bad = 0;
  const bool check = CheckOn() && checked < 4000;
  const uint32_t self = ctx.r3.u32, graphics = ctx.r4.u32, gem = ctx.r5.u32, sp0 = ctx.r1.u32;
  const uint32_t type = REX_LOAD_U32(REX_LOAD_U32(gem + 100) + 576);
  if (type > 15) return false;
  const uint64_t lr0 = ctx.lr;
  const uint32_t F = sp0 - 1056 - (check ? 1200 : 0);  // the check keeps clear of the recompiled body's frame
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;
  auto leave = [&](bool done) {
    ctx.r1.u32 = sp0;
    ctx.lr = lr0;
    ctx.r3.u64 = self; ctx.r4.u64 = graphics; ctx.r5.u64 = gem;
    return done;
  };
  Call(ctx, base, sub_8231A498, graphics);
  const uint32_t g3 = ctx.r3.u32;
  if (!g3) return leave(false);
  Call(ctx, base, sub_8240A6A0, g3, REX_LOAD_U32(0x82FADABCu));
  const uint32_t fx = ctx.r3.u32;
  if (!fx) return leave(false);
  Gem g;
  Compute(ctx, base, self, gem, type, g);
  uint32_t vec[10];
  if (!Ready(base, fx, g, vec)) return leave(false);

  std::memcpy(REX_RAW_ADDR(F + 112), g.enlarged, 60);
  Call(ctx, base, sub_82539148, gem + 12, F + 624);
  Call(ctx, base, sub_82539148, F + 112, F + 816);

  if (check) {
    uint8_t world[64], enlarged[64];  // kept outside the guest stack: the recompiled body's calls reuse that memory
    std::memcpy(world, REX_RAW_ADDR(F + 624), 64);
    std::memcpy(enlarged, REX_RAW_ADDR(F + 816), 64);
    leave(true);
    t_original = true;
    __imp__sub_829BA9C8(ctx, base);
    t_original = false;
    const uint32_t O = sp0 - 1056;  // the recompiled body's frame, still in place below the stack pointer
    ++checked;
    auto same = [&](const char* what, uint32_t want_at, const void* got, uint32_t bytes) {
      if (std::memcmp(REX_RAW_ADDR(want_at), got, bytes) == 0) return;
      uint32_t i = 0, w = 0, m = 0;
      for (; i + 4 < bytes; i += 4)
        if (std::memcmp(REX_RAW_ADDR(want_at + i), static_cast<const uint8_t*>(got) + i, 4) != 0) break;
      std::memcpy(&w, REX_RAW_ADDR(want_at + i), 4);
      std::memcpy(&m, static_cast<const uint8_t*>(got) + i, 4);
      if (++bad <= 20) Bj3HyperCheckReport(checked, bad, what, __builtin_bswap32(w), __builtin_bswap32(m));
    };
    for (const Value& v : g.v)
      same(v.name, REX_LOAD_U32(vec[&v - g.v]), v.be, v.count * 4);
    same("transform", O + 112, g.enlarged, 60);
    same("matrix", O + 624, world, 64);
    same("enlarged matrix", O + 816, enlarged, 64);
    if (checked % 1000 == 0) Bj3HyperCheckReport(checked, bad, nullptr, 0, 0);
    return leave(true);
  }

  Call(ctx, base, sub_8240F188, graphics);
  Call(ctx, base, sub_822DD8D8, self + 8196, F + 688);
  {
    ctx.r3.u64 = self + 8196;
    ctx.r4.u64 = F + 752;
    ctx.lr = 0x829BAA2Cu;
    const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(self + 8196));
    REX_CALL_INDIRECT_FUNC(target);
  }
  std::memcpy(REX_RAW_ADDR(F + 368), "Gem3D\0\0", 8);  // a std::string with its characters inside
  REX_STORE_U32(F + 384, 5);
  REX_STORE_U32(F + 388, 15);
  Call(ctx, base, sub_8256B798, fx, F + 368, 1);
  REX_STORE_U32(F + 88, REX_LOAD_U32(graphics + 116));
  Call(ctx, base, sub_8256BB88, fx, F + 84, F + 88);
  Call(ctx, base, sub_8240A648, g3, 0, 1);
  Call(ctx, base, sub_8240A350, g3, 5, 6);
  for (int i = 0; i < 9; ++i) effect::Store(base, vec[i], g.v[i].be, g.v[i].count);
  Call(ctx, base, sub_8240A468, g3, F + 688);
  Call(ctx, base, sub_8240A4D0, g3, F + 752);

  const uint32_t mesh = REX_LOAD_U32(REX_LOAD_U32(0x82FB23DCu) + 4 * (type + 664));
  for (uint32_t pass = 0; pass < 2; ++pass) {
    Call(ctx, base, sub_8240A2F8, g3, 2, pass);
    Call(ctx, base, sub_8240A3A8, g3, pass, 1 - pass);
    const uint32_t fade = Be(pass ? g.fade : g.fade_first);
    effect::Store(base, vec[9], &fade, 1);
    Call(ctx, base, sub_8240A400, g3, pass ? F + 624 : F + 816);
    Call(ctx, base, sub_8256C1A8, fx, F + 84, pass);
    Call(ctx, base, sub_8240A050, g3, mesh, F + 624, 0x82AD3C1Cu, 0);
    Call(ctx, base, sub_8256BC48, fx, F + 84, pass);
  }
  Call(ctx, base, sub_8256BB30, fx, F + 84);
  Call(ctx, base, sub_8240F248, graphics);
  return leave(true);
}

// --- The gem's step, sub_829B9AA8 from 0x829B9F9C to the end of the loop body. Main thread only.
// Path (transition +8420): +0 number of frames, +544 half-frame counter, +548 frame, +272 + 4 * gem the gem's frames of
// 36 bytes: position, turn, scale. Gem: +12 position, +24 turn matrix, +60 scale, +72 position, +84 place on the screen,
// +96 size factor, +104 distance.
inline bool s_camera_ready = false;
inline float s_view_proj[16];
inline void NewUpdate() { s_camera_ready = false; }

inline void Camera(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t frame) {
  const uint64_t lr = ctx.lr;
  Call(ctx, base, sub_822DD8D8, self + 8196, frame + 512);
  ctx.r3.u64 = self + 8196;
  ctx.r4.u64 = frame + 448;
  ctx.lr = 0x829BA130u;
  const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(self + 8196));
  REX_CALL_INDIRECT_FUNC(target);
  ctx.lr = lr;
  for (uint32_t r = 0; r < 4; ++r)
    for (uint32_t c = 0; c < 4; ++c) {
      float v = 0.0f;
      for (uint32_t k = 0; k < 4; ++k) v += RF(base, frame + 512 + 16 * r + 4 * k) * RF(base, frame + 448 + 16 * k + 4 * c);
      s_view_proj[4 * r + c] = v;
    }
  s_camera_ready = true;
}

// Half way from angle a to angle b, the short way round (sub_829B90F0).
inline float HalfTurn(float a, float b) {
  constexpr float kFull = 6.2831854820251465f, kPi = 3.1415927410125732f;
  float d = float(std::fmod(double(b - a), double(kFull)));
  if (d < 0.0f) d += kFull;
  if (d > kPi) d = -(kFull - d);
  float r = float(std::fmod(double(d * 0.5f + a), double(kFull)));
  if (r < 0.0f) r += kFull;
  return r;
}

// The gem's words +12 .. +104 (index 0 .. 23); index 22 (+100) is a pointer and stays.
inline void Step(uint8_t* base, uint32_t self, uint32_t row, uint32_t col, int32_t type, float* g) {
  const uint32_t path = REX_LOAD_U32(self + 8420), frame = REX_LOAD_U32(path + 548);
  const uint32_t at = REX_LOAD_U32(path + 4 * (68 + 8 * row + col)) + 36 * frame;
  const bool half = (REX_LOAD_U32(path + 544) & 1) && frame != REX_LOAD_U32(path) - 1;
  float p[3], turn[3], scale[3];
  for (uint32_t i = 0; i < 3; ++i) {
    p[i] = RF(base, at + 4 * i);
    turn[i] = RF(base, at + 12 + 4 * i);
    scale[i] = RF(base, at + 24 + 4 * i);
    if (half) {
      p[i] = (RF(base, at + 36 + 4 * i) + p[i]) * 0.5f;
      turn[i] = HalfTurn(turn[i], RF(base, at + 48 + 4 * i));
      scale[i] = (RF(base, at + 60 + 4 * i) + scale[i]) * 0.5f;
    }
  }
  if (type >= 0) {
    const float k = RF(base, 0x82B102BCu + 4 * uint32_t(type));
    for (float& v : scale) v *= k;
  }
  const float sx = std::sin(turn[0]), cx = std::cos(turn[0]), sy = std::sin(turn[1]), cy = std::cos(turn[1]);
  const float sz = std::sin(turn[2]), cz = std::cos(turn[2]);
  for (uint32_t i = 0; i < 3; ++i) g[i] = g[15 + i] = p[i];
  // turn about x, then y, then z
  g[3] = cy * cz;                 g[4] = cy * sz;                 g[5] = -sy;
  g[6] = sx * sy * cz - cx * sz;  g[7] = sx * sy * sz + cx * cz;  g[8] = sx * cy;
  g[9] = cx * sy * cz + sx * sz;  g[10] = cx * sy * sz - sx * cz; g[11] = cx * cy;
  g[12] = scale[0];
  g[13] = scale[1];
  g[14] = -scale[2];
  const float* m = s_view_proj;
  float q[4];
  for (uint32_t c = 0; c < 4; ++c) q[c] = p[0] * m[c] + p[1] * m[4 + c] + p[2] * m[8 + c] + m[12 + c];
  const float inv = 1.0f / q[3];
  g[18] = q[0] * inv;
  g[19] = q[1] * inv;
  g[20] = q[2] * inv;
  g[21] = q[2] < 500.0f ? 3.0f : 3225.0f / q[2];
  const float dx = RF(base, self + 8200) - p[0], dy = RF(base, self + 8204) - p[1], dz = RF(base, self + 8208) - p[2];
  g[23] = std::sqrt(dx * dx + dy * dy + dz * dz);
}

inline float s_expected[24];
inline bool s_compare = false;
inline uint64_t s_steps = 0, s_steps_bad = 0;

// list = the transition's vector of visible gems (+8180); value = where the gem's address is kept on the stack.
inline bool HookStep(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t gem, uint32_t row, uint32_t col, uint32_t type,
                     uint32_t frame) {
  if (!On()) return false;
  const uint64_t lr = ctx.lr;
  if (!s_camera_ready) Camera(ctx, base, self, frame);
  if (CheckOn() && s_steps < 20000) {
    Step(base, self, row, col, int32_t(type), s_expected);
    s_compare = true;
    return false;
  }
  float g[24];
  Step(base, self, row, col, int32_t(type), g);
  for (uint32_t i = 0; i < 24; ++i)
    if (i != 22) REX_STORE_U32(gem + 12 + 4 * i, __builtin_bswap32(Be(g[i])));
  const uint32_t list = self + 8180, end = REX_LOAD_U32(list + 4);
  if (end && end != REX_LOAD_U32(list + 8)) {
    REX_STORE_U32(end, gem);
    REX_STORE_U32(list + 4, end + 4);
  } else {
    ctx.r3.u64 = list;
    ctx.r4.u64 = frame + 88;
    ctx.lr = 0x829BA244u;
    sub_822DB490(ctx, base);
  }
  ctx.lr = lr;
  return true;
}
// Check mode: after the original's own step.
inline void CompareStep(uint8_t* base, uint32_t gem) {
  if (!s_compare) return;
  s_compare = false;
  ++s_steps;
  for (uint32_t i = 0; i < 24; ++i) {
    if (i == 22) continue;
    const float want = RF(base, gem + 12 + 4 * i), got = s_expected[i];
    if (std::fabs(want - got) <= 2e-4f * std::fmax(1.0f, std::fabs(want))) continue;
    static const char* const kName[] = {"step: position", "step: turn", "step: scale", "step: position copy", "step: screen", "step: distance"};
    const char* what = kName[i < 3 ? 0 : i < 12 ? 1 : i < 15 ? 2 : i < 18 ? 3 : i < 22 ? 4 : 5];
    if (++s_steps_bad <= 20) Bj3HyperCheckReport(s_steps, s_steps_bad, what, __builtin_bswap32(Be(want)), __builtin_bswap32(Be(got)));
  }
  if (s_steps % 4000 == 0) Bj3HyperCheckReport(s_steps, s_steps_bad, nullptr, 0, 1);
}
}  // namespace bejeweled3::hyper
