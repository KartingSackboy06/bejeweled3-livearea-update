// bejeweled3-vita (apply_vita_gemlight_native.py, 2026-12-18): native sub_82A28A58, the per-gem light pass (board r3,
// graphics r4, gem r5): for every effect that is a light (radius +96 > 0) within reach of the gem, the gem is drawn
// once more lit by it (sub_82A1FB20). The original walks all 24 effect lists for every gem (64 x every effect on the
// board). Here the lights are collected once per board draw (sub_82A26FE8, which draws all gems and updates nothing)
// and each gem tests only those: same lights, same order, same distance test, same calls.
// Passes that cannot be seen are skipped (visual only): the light pass's pixel shader (LightPosition, LightParams) gives
//   saturate((N.L) / (D * params.y) - D * params.z) * params.x * colour,  D = distance in texture units,
// which reaches zero at some distance. The brightest value any pixel of the gem's cel can get is computed from the
// nearest point of the cel, with a margin for the normal map; below 1.5/255 the pass is not drawn. "[gemlight]" log line
// every 4096 passes. ux0:data/bejeweled3/noglcull.txt draws them all.
// Off when ux0:data/bejeweled3/nogl.txt exists (the recompiled body runs).
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <vector>

REX_EXTERN(sub_8240BB58);  // Graphics::SetColor
REX_EXTERN(sub_82A1FB20);  // draw the gem lit by one light

void Bj3GemLightReport(uint32_t drawn, uint32_t skipped);  // bejeweled3_frame_hooks.cpp

namespace bejeweled3::gemlight {
inline bool CullOn() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/noglcull.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0;
}
inline bool On() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/nogl.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0;
}
inline float LF(uint8_t* base, uint32_t a) { uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }

struct Light { uint32_t effect, owner; float x, y, r2, z, p[3], bright, shine; };  // p: LightParams, bright: colour 0..1
inline std::vector<Light> g_lights;
inline int g_depth = 0;        // inside a board draw
inline uint32_t g_mgr = 0;     // the effects manager g_lights was collected from (0 = not collected)
struct Scope {  // one board draw
  Scope() { ++g_depth; g_mgr = 0; }
  ~Scope() { --g_depth; g_mgr = 0; }
};

// A hypercube's light on the gems around it (user, 2026-12-19: constant light hurts the eye and hides the gems' colours): a soft
// pulse of 1.2 s every 9 s, every cube at its own time. Visual only. ux0:data/bejeweled3/cubeshine.txt: seconds from pulse to
// pulse, 0 = always, as the game does.
inline float CubeShine(uint32_t id, uint32_t now) {
  static const uint32_t every = [] {
    int s = 9;
    if (FILE* f = std::fopen("ux0:data/bejeweled3/cubeshine.txt", "rb")) { if (std::fscanf(f, "%d", &s) != 1) s = 9; std::fclose(f); }
    return uint32_t(std::clamp(s, 0, 600)) * 100u;  // in updates
  }();
  constexpr uint32_t kPulse = 120;
  if (every <= kPulse) return 1.0f;
  const uint32_t t = (now + id * (every * 618u / 1000u)) % every;  // golden ratio: gems with ids in a row are spread evenly
  if (t >= kPulse) return 0.0f;
  const float s = std::sin(3.14159265f * float(t) / float(kPulse));
  return s * s;
}
struct Dim {  // while a light is drawn: its strength in the effect, scaled
  uint8_t* base;
  uint32_t at = 0, was = 0;
  Dim(uint8_t* b, const Light& l) : base(b) {
    if (l.shine >= 1.0f) return;
    at = l.effect + 100;
    was = REX_LOAD_U32(at);
    uint32_t v;
    std::memcpy(&v, &l.p[0], 4);
    REX_STORE_U32(at, v);
  }
  ~Dim() { if (at) REX_STORE_U32(at, was); }
};

inline void Collect(uint8_t* base, uint32_t mgr) {
  uint32_t cubes[64], n_cubes = 0;
  const uint32_t board = REX_LOAD_U32(mgr + 160), now = board ? REX_LOAD_U32(board + 36) : 0;
  for (uint32_t i = 0; board && i < 64; ++i) {
    const uint32_t gem = REX_LOAD_U32(board + 204 + 4 * i);
    if (gem && (REX_LOAD_U32(gem + 584) & 2u)) cubes[n_cubes++] = REX_LOAD_U32(gem + 4);
  }
  g_lights.clear();
  for (uint32_t l = 0; l < 24; ++l) {
    const uint32_t lo = REX_LOAD_U32(mgr + 164 + l * 16), hi = REX_LOAD_U32(mgr + 168 + l * 16);
    for (uint32_t i = 0, n = uint32_t(int32_t(hi - lo) >> 2); i < n; ++i) {
      const uint32_t e = REX_LOAD_U32(lo + 4 * i);
      const float r = LF(base, e + 96);
      if (!(r > 0.0f)) continue;
      float shine = 1.0f;
      const uint32_t owner = REX_LOAD_U32(e + 440);
      for (uint32_t c = 0; c < n_cubes; ++c) if (cubes[c] == owner) { shine = CubeShine(owner, now); break; }
      if (shine <= 0.0f) continue;
      int32_t top = 0;
      for (uint32_t c = 0; c < 3; ++c) top = std::max(top, int32_t(REX_LOAD_U32(e + 112 + 4 * c)));
      g_lights.push_back({e, owner, LF(base, e + 16), LF(base, e + 20), r * r, LF(base, e + 24),
                          {LF(base, e + 100) * shine, LF(base, e + 424), LF(base, e + 428)}, float(top) / 255.0f, shine});
    }
  }
  g_mgr = g_depth ? mgr : 0;
}

// The gem's cel in its normal map (the image sub_82A1FB20 takes by gem type) and the screen scale.
struct Cel { bool ok = false; float w, h, W, H, k; };
inline Cel GemCel(uint8_t* base, uint32_t gem) {
  Cel c;
  const uint32_t idx = REX_LOAD_U32(gem + 576) + 1133u;
  if (idx > 4096u) return c;
  const uint32_t slot = REX_LOAD_U32(0x82B037F0u + idx * 4u);
  const uint32_t img = slot ? REX_LOAD_U32(slot) : 0;
  if (!img) return c;
  const int32_t W = int32_t(REX_LOAD_U32(img + 44)), H = int32_t(REX_LOAD_U32(img + 48));
  const int32_t rows = int32_t(REX_LOAD_U32(img + 52)), cols = int32_t(REX_LOAD_U32(img + 56));
  if (W <= 0 || H <= 0 || rows <= 0 || cols <= 0) return c;
  c.W = float(W); c.H = float(H); c.w = float(W / cols); c.h = float(H / rows);
  c.k = float(int32_t(REX_LOAD_U32(REX_LOAD_U32(0x82FB23DCu) + 2160))) / 1200.0f;
  c.ok = true;
  return c;
}
// true: no pixel of the cel can get brighter than 1.5/255 from this light (lx, ly: light minus the gem's corner)
inline bool Invisible(const Cel& c, const Light& l, float lx, float ly) {
  if (!c.ok || !(l.p[1] > 0.0f) || !(l.p[2] >= 0.0f)) return false;
  const float x = lx * c.k, y = ly * c.k;
  const float dx = (x < 0 ? -x : x > c.w ? x - c.w : 0.0f) / c.W, dy = (y < 0 ? -y : y > c.h ? y - c.h : 0.0f) / c.H;
  const float D = std::sqrt(dx * dx + dy * dy + l.z * l.z);
  if (!(D > 0.0f)) return false;
  const float v = 1.15f / (D * l.p[1]) - D * l.p[2];
  return std::min(v, 1.0f) * l.p[0] * l.bright < 1.5f / 255.0f;
}

inline bool Draw(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t board = ctx.r3.u32, g = ctx.r4.u32, gem = ctx.r5.u32;
  const uint32_t mgr = REX_LOAD_U32(board + 4720);
  if (g_mgr != mgr || g_mgr == 0) Collect(base, mgr);
  if (g_lights.empty()) return true;
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 208;
  const uint64_t lr0 = ctx.lr;
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;
  const uint32_t b = REX_LOAD_U32(gem), id = REX_LOAD_U32(gem + 4);
  ctx.r3.u64 = b; ctx.lr = 0x82A28AE4u;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(b) + 700));
  const float gx = (float(ctx.r3.s32) + LF(base, gem + 16)) + 64.0f;
  ctx.r3.u64 = b; ctx.lr = 0x82A28B20u;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(b) + 704));
  const float gy = (float(ctx.r3.s32) + LF(base, gem + 20)) + 64.0f;
  static uint32_t drawn = 0, skipped = 0;
  const Cel cel = CullOn() ? GemCel(base, gem) : Cel{};
  for (size_t i = 0; i < g_lights.size(); ++i) {
    const Light l = g_lights[i];
    if (l.owner == id) continue;
    const float dx = gx - l.x, dy = gy - l.y;
    if (float(double(dy) * double(dy) + double(dx * dx)) > l.r2) continue;
    if (drawn + skipped == 4096) { Bj3GemLightReport(drawn, skipped); drawn = skipped = 0; }
    if (Invisible(cel, l, l.x - (gx - 64.0f), l.y - (gy - 64.0f))) { ++skipped; continue; }
    ++drawn;
    const Dim dim(base, l);
    ctx.r3.u64 = g; ctx.r4.u64 = l.effect + 112; ctx.lr = 0x82A28B74u;
    sub_8240BB58(ctx, base);
    ctx.r3.u64 = board; ctx.r4.u64 = g; ctx.r5.u64 = gem;
    ctx.f1.f64 = LF(base, l.effect + 16); ctx.f2.f64 = LF(base, l.effect + 20); ctx.f3.f64 = LF(base, l.effect + 24);
    ctx.f4.f64 = LF(base, l.effect + 100); ctx.f5.f64 = LF(base, l.effect + 424); ctx.f6.f64 = LF(base, l.effect + 428);
    ctx.lr = 0x82A28BA0u;
    sub_82A1FB20(ctx, base);
  }
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
  return true;
}
}  // namespace bejeweled3::gemlight
