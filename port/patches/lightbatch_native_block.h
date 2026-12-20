// bejeweled3-vita (apply_vita_lightbatch_native.py, 2026-12-19): the lights on the gems, drawn together.
//   sub_82A1FB20 (board r3, graphics r4, gem r5, light x y z f1-f3, parameters f4-f6) draws a gem once more lit by one light.
// For every light the game saves the graphics state, opens the effect, sets two values by name, draws one picture, closes the
// effect and restores the state: ~18 times a frame around two flame gems. Lights only add brightness, so their place in the
// order among the resting gems does not matter: they are kept while the board's gem loop runs (sub_82A26FE8) and drawn right
// after it, before the swapping gems, with the effect open once. Between two lights the waiting quads are sent
// (sub_8255F470) and only the two constants change.
// A light whose graphics state is not the one of the gem loop, and any effect this code does not know, is drawn by the game's code.
// Off: ux0:data/bejeweled3/nolightbatch.txt. Check: lightcheck.txt draws every light with the game's code first (the lights
// look twice as bright then) and compares the 64 shader constants and the picture's arguments.
#pragma once
#include <cstring>
#include <vector>
#include "bj3_gemlist_native.h"

REX_EXTERN(sub_82A1FB20);
REX_EXTERN(sub_8240BB58);
REX_EXTERN(sub_82409F70);
REX_EXTERN(sub_8243B190);
REX_EXTERN(sub_8243B240);
REX_EXTERN(sub_82992618);
REX_EXTERN(sub_82992670);
REX_EXTERN(sub_822C3CD8);
REX_EXTERN(sub_822C3DE8);
REX_EXTERN(sub_822C3D78);
REX_EXTERN(sub_8240E160);
REX_EXTERN(sub_8255F470);
void Bj3LightBatchReport(uint64_t batches, uint64_t lights, uint64_t direct, uint64_t bad, const char* what, uint32_t where,
                         uint32_t want, uint32_t got);

namespace bejeweled3::lightbatch {
using effect::Be;
using effect::RF;
using hyper::Call;

inline bool On() { static const bool on = !effect::Exists("ux0:data/bejeweled3/nolightbatch.txt"); return on; }
inline bool CheckOn() { static const bool on = effect::Exists("ux0:data/bejeweled3/lightcheck.txt"); return on; }

struct Item { uint32_t gem, effect; float x, y, z, p[3]; };
struct Sign {  // position, scale, origin and clipping of the graphics, the pushed colours
  uint32_t w[15];
  bool operator==(const Sign& o) const { return std::memcmp(w, o.w, sizeof w) == 0; }
};
inline std::vector<Item> g_items;
inline bool g_open = false;
inline uint32_t g_graphics = 0;
inline Sign g_sign;
inline uint64_t s_batches = 0, s_lights = 0, s_direct = 0, s_bad = 0;

inline Sign Read(uint8_t* base, uint32_t g) {
  Sign s{};
  for (uint32_t i = 0; i < 10; ++i) s.w[i] = REX_LOAD_U32(g + 8 + 4 * i);
  const uint32_t lo = REX_LOAD_U32(g + 48), hi = REX_LOAD_U32(g + 52);
  s.w[10] = hi - lo;
  if (hi != lo) for (uint32_t i = 0; i < 4; ++i) s.w[11 + i] = REX_LOAD_U32(hi - 16 + 4 * i);
  return s;
}

inline void Begin(uint8_t* base, uint32_t g) {  // the board drawing starts
  g_open = On();
  g_items.clear();
  if (!g_open) return;
  g_graphics = g;
  g_sign = Read(base, g);
}
// true: the light will be drawn by Flush()
inline bool Queue(uint8_t* base, uint32_t g, uint32_t gem, uint32_t effect) {
  if (!g_open) return false;
  if (g != g_graphics || !(Read(base, g) == g_sign)) { ++s_direct; return false; }
  g_items.push_back({gem, effect, RF(base, effect + 16), RF(base, effect + 20), RF(base, effect + 24),
                     {RF(base, effect + 100), RF(base, effect + 424), RF(base, effect + 428)}});
  return true;
}

struct Draw { uint32_t img = 0, x = 0, y = 0, cel = 0; };
inline Draw s_seen;
inline void Seen(PPCContext& ctx) {  // sub_8240E160, check mode only
  if (CheckOn()) s_seen = {ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32};
}

inline void Direct(PPCContext& ctx, uint8_t* base, uint32_t board, const Item& it) {
  Call(ctx, base, sub_8240BB58, g_graphics, it.effect + 112);
  ctx.r3.u64 = board; ctx.r4.u64 = g_graphics; ctx.r5.u64 = it.gem;
  ctx.f1.f64 = it.x; ctx.f2.f64 = it.y; ctx.f3.f64 = it.z;
  ctx.f4.f64 = it.p[0]; ctx.f5.f64 = it.p[1]; ctx.f6.f64 = it.p[2];
  ctx.lr = 0x82A28BA0u;
  sub_82A1FB20(ctx, base);
}

inline int32_t Trunc(float f) { return int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(double(f))))); }
inline float FromInt(uint32_t v) { return float(int32_t(v)); }

// What one light changes: the two values and the picture.
struct Light { uint32_t value[2][4]; Draw d; };
inline void Work(PPCContext& ctx, uint8_t* base, uint32_t F, const Item& it, Light& l) {
  const uint32_t app = REX_LOAD_U32(0x82FB23DCu);
  Call(ctx, base, sub_8243B190, REX_LOAD_U32(0x82FAD6C0u));
  const int32_t cels = ctx.r3.s32;
  float f = float(cels) * RF(base, it.gem + 392);
  if (!(f < float(cels - 1))) f = float(cels - 1);
  l.d.cel = uint32_t(Trunc(f));
  const uint32_t index = REX_LOAD_U32(it.gem + 576) + 1133u;
  l.d.img = REX_LOAD_U32(REX_LOAD_U32(0x82B037F0u + 4 * index));
  Call(ctx, base, sub_8243B240, F + 176, l.d.img, l.d.cel);
  const float rx = FromInt(REX_LOAD_U32(F + 176)), ry = FromInt(REX_LOAD_U32(F + 180));
  Call(ctx, base, sub_82992670, it.gem);
  const float gx = float(ctx.f1.f64);
  Call(ctx, base, sub_82992618, it.gem);
  const float gy = float(ctx.f1.f64);
  const float k = FromInt(REX_LOAD_U32(app + 2160)), c = RF(base, 0x82277660u + 364);
  const float lx = (k * it.x) * c, ly = (k * it.y) * c, sx = k * gx, sy = k * gy;
  const float dx = float(double(lx) - double(sx) * double(c)), dy = float(double(ly) - double(sy) * double(c));
  l.value[0][0] = Be((dx + rx) / FromInt(REX_LOAD_U32(l.d.img + 44)));
  l.value[0][1] = Be((dy + ry) / FromInt(REX_LOAD_U32(l.d.img + 48)));
  l.value[0][2] = Be(it.z);
  for (int i = 0; i < 3; ++i) l.value[1][i] = Be(it.p[i]);
  l.value[0][3] = l.value[1][3] = 0;
  l.d.x = uint32_t(Trunc(sx * c));
  l.d.y = uint32_t(Trunc(sy * c));
}

struct Place { uint8_t value; bool vertex; uint16_t reg; };
// Where the open pass keeps the two values. false = something this code does not know.
inline bool Places(uint8_t* base, uint32_t fx, const uint32_t* vec, Place* out, uint32_t& n) {
  n = 0;
  const uint32_t technique = REX_LOAD_U32(fx + 60);
  if (!technique || REX_LOAD_U32(technique + 12) != fx + 12) return false;
  const uint32_t def = REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(technique + 16)) + 8);
  for (uint32_t k = 0; k < 2; ++k)
    for (uint32_t e = REX_LOAD_U32(def + 76 + 32 * k), end = REX_LOAD_U32(def + 80 + 32 * k); e < end; e += 72) {
      if (REX_LOAD_U32(e) != 0) continue;  // a texture
      const uint32_t v = effect::Find(base, fx + 12, e + 4);
      if (!v || (v != vec[0] && v != vec[1])) continue;
      if (n == 4 || REX_LOAD_U32(e + 68) != 1 || REX_LOAD_U32(e + 64) >= 32) return false;
      out[n++] = {uint8_t(v == vec[1]), k == 0, uint16_t(REX_LOAD_U32(e + 64))};
    }
  return n != 0;
}

struct Constants { uint32_t w[2][128]; Draw d; };
inline void Snapshot(uint8_t* base, uint32_t regs, Constants& c) {
  std::memcpy(c.w[0], REX_RAW_ADDR(regs + 1920), 512);
  std::memcpy(c.w[1], REX_RAW_ADDR(regs + 6016), 512);
}

inline bool Batch(PPCContext& ctx, uint8_t* base, uint32_t board, uint32_t F, uint32_t g3) {
  const uint32_t g = g_graphics;
  Call(ctx, base, sub_8240A6A0, g3, REX_LOAD_U32(0x82FAEB90u));
  const uint32_t fx = ctx.r3.u32;
  if (!fx || REX_LOAD_U32(fx) != hyper::kEffectVtable || REX_LOAD_U32(fx + 64) != 0) return false;
  const uint32_t vec[2] = {effect::FindName(base, fx + 12, reinterpret_cast<const uint8_t*>("LightPosition"), 13),
                           effect::FindName(base, fx + 12, reinterpret_cast<const uint8_t*>("LightParams"), 11)};
  for (uint32_t v : vec) {  // there with their size after the first light of the effect
    if (!v) return false;
    const uint32_t begin = REX_LOAD_U32(v);
    if (!begin || REX_LOAD_U32(v + 4) - begin != 16) return false;
  }
  gemlist::Session s{};
  s.device = REX_LOAD_U32(g3 + 4);
  s.manager = REX_LOAD_U32(s.device + 116);
  s.regs = REX_LOAD_U32(s.manager + 504);

  static std::vector<Constants> want;
  if (CheckOn()) {
    want.resize(g_items.size());
    for (size_t i = 0; i < g_items.size(); ++i) {
      Direct(ctx, base, board, g_items[i]);
      Snapshot(base, s.regs, want[i]);  // undone states are sent with the next draw only
      want[i].d = s_seen;
    }
  }

  Call(ctx, base, sub_8240F188, g);
  REX_STORE_U8(g + 104, 1);
  REX_STORE_U32(g + 100, 1);
  Light l;
  Place place[4];
  uint32_t places = 0;
  bool ok = true;
  for (size_t i = 0; i < g_items.size(); ++i) {
    Work(ctx, base, F, g_items[i], l);
    if (i == 0) {
      for (int v = 0; v < 2; ++v) effect::Store(base, vec[v], l.value[v], 4);
      REX_STORE_U32(F + 96, fx);
      REX_STORE_U32(F + 104, 1);
      REX_STORE_U32(F + 108, 0);
      Call(ctx, base, sub_822C3CD8, F + 96, g);
      if (REX_LOAD_U32(F + 104) != 1 || !Places(base, fx, vec, place, places)) { ok = false; break; }
      s.vs_slots = gemlist::Table(base, s.manager, 208);
      s.ps_slots = gemlist::Table(base, s.manager, 192);
    } else {
      Call(ctx, base, sub_8255F470, s.device);  // the quads of the light before
      for (uint32_t p = 0; p < places; ++p)
        gemlist::PutConstant(ctx, base, s, place[p].vertex, place[p].reg, l.value[place[p].value]);
    }
    Call(ctx, base, sub_8240BB58, g, g_items[i].effect + 112);
    Call(ctx, base, sub_8240E160, g, l.d.img, l.d.x, l.d.y, l.d.cel);
    if (CheckOn()) {
      Call(ctx, base, sub_8255F470, s.device);
      static Constants got;
      Snapshot(base, s.regs, got);
      auto bad = [&](const char* what, uint32_t where, uint32_t a, uint32_t b) {
        if (a != b && ++s_bad <= 30) Bj3LightBatchReport(s_batches, s_lights, s_direct, s_bad, what, where, a, b);
      };
      for (uint32_t k = 0; k < 2; ++k)
        for (uint32_t w = 0; w < 128; ++w)
          bad(k ? "pixel constant" : "vertex constant", w, __builtin_bswap32(want[i].w[k][w]), __builtin_bswap32(got.w[k][w]));
      bad("picture", 0, want[i].d.img, l.d.img);
      bad("picture x", uint32_t(i), want[i].d.x, l.d.x);
      bad("picture y", uint32_t(i), want[i].d.y, l.d.y);
      bad("picture cel", uint32_t(i), want[i].d.cel, l.d.cel);
    }
  }
  if (ok) for (int v = 0; v < 2; ++v) effect::Store(base, vec[v], l.value[v], 4);  // as the last light leaves them
  if (REX_LOAD_U32(F + 108) < REX_LOAD_U32(F + 104)) Call(ctx, base, sub_822C3DE8, F + 96);
  Call(ctx, base, sub_822C3D78, F + 96);
  Call(ctx, base, sub_8240F248, g);
  return ok;
}

// After the board's loop over the resting gems. sp = the guest stack pointer there. The caller keeps its registers in
// locals and expects the context as it was, so the volatile registers are put back.
inline void Flush(PPCContext& ctx, uint8_t* base, uint32_t board, uint32_t sp) {
  if (!g_open) return;
  g_open = false;
  if (g_items.empty()) return;
  const PPCRegister r[] = {ctx.r0, ctx.r1, ctx.r2, ctx.r3, ctx.r4, ctx.r5, ctx.r6, ctx.r7, ctx.r8, ctx.r9, ctx.r10, ctx.r11, ctx.r12};
  const PPCRegister f[] = {ctx.f0, ctx.f1, ctx.f2, ctx.f3, ctx.f4, ctx.f5, ctx.f6, ctx.f7, ctx.f8, ctx.f9, ctx.f10, ctx.f11, ctx.f12, ctx.f13};
  const uint64_t lr = ctx.lr;
  const uint32_t F = sp - 512;
  REX_STORE_U32(F, sp);
  ctx.r1.u64 = F;
  ctx.r3.u64 = board;
  ctx.lr = 0x82A1FB74u;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(board) + 716));
  if (!(ctx.f1.f64 < 1.0) && REX_LOAD_U8(board + 4992) == 0) {  // sub_82A1FB20 draws nothing otherwise
    Call(ctx, base, sub_8231A498, g_graphics);
    const uint32_t g3 = ctx.r3.u32;
    if (g3) {
      Call(ctx, base, sub_82409F70, g3);
      if (ctx.r3.u32 & 0xFF) {
        ++s_batches;
        s_lights += g_items.size();
        if (Batch(ctx, base, board, F, g3)) {
          REX_STORE_U32(0x82FB23F0u, REX_LOAD_U32(0x82FB23F0u) + uint32_t(g_items.size()));
        } else {
          s_direct += g_items.size();
          for (const Item& it : g_items) Direct(ctx, base, board, it);
        }
        if (s_batches % 1000 == 0) Bj3LightBatchReport(s_batches, s_lights, s_direct, s_bad, nullptr, 0, 0, 0);
      }
    }
  }
  ctx.r0 = r[0]; ctx.r1 = r[1]; ctx.r2 = r[2]; ctx.r3 = r[3]; ctx.r4 = r[4]; ctx.r5 = r[5]; ctx.r6 = r[6]; ctx.r7 = r[7];
  ctx.r8 = r[8]; ctx.r9 = r[9]; ctx.r10 = r[10]; ctx.r11 = r[11]; ctx.r12 = r[12];
  ctx.f0 = f[0]; ctx.f1 = f[1]; ctx.f2 = f[2]; ctx.f3 = f[3]; ctx.f4 = f[4]; ctx.f5 = f[5]; ctx.f6 = f[6]; ctx.f7 = f[7];
  ctx.f8 = f[8]; ctx.f9 = f[9]; ctx.f10 = f[10]; ctx.f11 = f[11]; ctx.f12 = f[12]; ctx.f13 = f[13];
  ctx.lr = lr;
}
}  // namespace bejeweled3::lightbatch
