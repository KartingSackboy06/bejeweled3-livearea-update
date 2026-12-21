// bejeweled3-vita (apply_vita_ore_batch.py, 2026-12-21): Diamond Mine's ores, crystals and treasures (dig items) drawn in one
// batch. sub_829F9FE0 (item r3, graphics r4, sparkles r5) draws the item's picture, then for each of its layers (item +0/+4,
// 20 bytes each): masking 2 + the layer's mask picture, masking 3 + its sparkles (layer +0/+4, 12 bytes: x, y, age 0-100;
// additive, fading below 20 and above 80), masking 1 + a white rectangle that clears the mask, masking 0. Every masking change
// sends the waiting quads (4 per layer, ~16 per item on screen).
// Here, inside the board's piece loop (82A26FE8, loop 82A2715C-82A27220), the item's picture is drawn in place (the game's
// body with r5 = 0) and its layers are noted; after the loop all masks are drawn, then all sparkles, then all clearing
// rectangles: 4 masking changes a frame. Visual only (a sparkle near an item's edge may show on a neighbour's mask).
// Off: ux0:data/bejeweled3/nooreb.txt. Anything unusual (a colour on the stack, no 3D device) is drawn by the game as before.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

REX_EXTERN(sub_8240A6B8);  // Graphics3D::SetMasking(mode, f1, f2)
REX_EXTERN(sub_8240BB58);  // Graphics::SetColor(color*)
REX_EXTERN(sub_8240D810);  // Graphics::DrawImage(image, x, y)
REX_EXTERN(sub_8240A9D8);  // Graphics::FillRect(x, y, w, h)
REX_EXTERN(sub_8231C808);  // Image::GetWidth
REX_EXTERN(sub_8231CB40);  // Image::GetHeight
void Bj3OreBatchReport(uint64_t flushes, uint64_t items, uint64_t layers, uint64_t sparkles);  // bejeweled3_frame_hooks.cpp

namespace bejeweled3::orebatch {
inline bool On() {
  static const bool on = [] {
    if (std::FILE* f = std::fopen("ux0:data/bejeweled3/nooreb.txt", "rb")) { std::fclose(f); return false; }
    return true;
  }();
  return on;
}

inline float LF(uint8_t* base, uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline double LD(uint8_t* base, uint32_t a) { const uint64_t v = REX_LOAD_U64(a); double d; std::memcpy(&d, &v, 8); return d; }
inline void SF(uint8_t* base, uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); REX_STORE_U32(a, v); }
inline int32_t Trunc(double v) { return int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(v)))); }

struct Item { uint32_t item, g; float tx, ty; uint32_t clip[4]; };
inline bool g_open = false;
inline std::vector<Item> g_items;
inline uint64_t s_flushes = 0, s_items = 0, s_layers = 0, s_sparkles = 0;

inline void Begin() {
  g_open = On();
  g_items.clear();
}

// Top of sub_829F9FE0: inside the piece loop, an item with sparkles is noted and the game's body draws only its picture.
inline bool Hook(PPCContext& ctx, uint8_t* base) {
  if (!g_open || (ctx.r5.u32 & 0xFF) == 0) return false;
  const uint32_t item = ctx.r3.u32, g = ctx.r4.u32;
  if (REX_LOAD_U32(g + 52) != REX_LOAD_U32(g + 48) || REX_LOAD_U32(g + 120) == 0) return false;  // colour stack, no 3D
  if (!g_items.empty() && g_items.front().g != g) return false;
  Item it{item, g, LF(base, g + 8), LF(base, g + 12), {}};
  for (int i = 0; i < 4; ++i) it.clip[i] = REX_LOAD_U32(g + 32 + 4 * i);
  g_items.push_back(it);
  ctx.r5.u64 = 0;
  return false;
}

// images[i] (0 for -1) and their offsets on the item sheet (0x82FAF990 table, x / y)
inline uint32_t Image(uint8_t* base, int32_t i) {
  return i == -1 ? 0u : REX_LOAD_U32(REX_LOAD_U32(0x82B037F0u + 4u * uint32_t(i)));
}
inline void Offset(uint8_t* base, int32_t i, int32_t* x, int32_t* y) {
  const uint32_t e = REX_LOAD_U32(0x82FAF990u + 4u * uint32_t(i));
  *x = e ? int32_t(REX_LOAD_U32(e)) : 0;
  *y = e ? int32_t(REX_LOAD_U32(e + 4)) : 0;
}

// After the piece loop: masks, sparkles, clearing rectangles of every noted item.
inline void Flush(PPCContext& ctx, uint8_t* base, uint32_t sp) {
  if (!g_open) return;
  g_open = false;
  if (g_items.empty()) return;
  const PPCContext saved = ctx;
  const uint32_t F = sp - 1024;  // +128 a colour
  REX_STORE_U32(F, sp);
  ctx.r1.u64 = F;
  const uint32_t g = g_items.front().g, g3d = REX_LOAD_U32(g + 120), C = F + 128;
  uint32_t keep[16];  // trans, clip, colour, draw mode, colorize
  const uint32_t keep_at[] = {8, 12, 32, 36, 40, 44, 80, 84, 88, 92, 100};
  for (int i = 0; i < 11; ++i) keep[i] = REX_LOAD_U32(g + keep_at[i]);
  const uint8_t colorize = REX_LOAD_U8(g + 104);
  const uint32_t K = 0x82277660u;
  const double f25 = LF(base, K + 384), f26 = LF(base, K + 288), f21 = LF(base, K + 536), f22 = LF(base, K + 4);
  const double f23 = LD(base, K + 640), f24 = LD(base, K + 648);
  const int32_t scale = int32_t(REX_LOAD_U32(REX_LOAD_U32(0x82FB23DCu) + 2160));
  auto masking = [&](uint32_t mode, double a, double b) {
    ctx.r3.u64 = g3d; ctx.r4.u64 = mode; ctx.r5.u64 = 0; ctx.f1.f64 = a; ctx.f2.f64 = b; ctx.lr = 0x829FA198u;
    sub_8240A6B8(ctx, base);
  };
  auto color = [&](int32_t r, int32_t gg, int32_t b, int32_t a) {
    REX_STORE_U32(C, uint32_t(r)); REX_STORE_U32(C + 4, uint32_t(gg)); REX_STORE_U32(C + 8, uint32_t(b)); REX_STORE_U32(C + 12, uint32_t(a));
    ctx.r3.u64 = g; ctx.r4.u64 = C; ctx.lr = 0x829FA144u;
    sub_8240BB58(ctx, base);
  };
  auto draw = [&](uint32_t img, int32_t x, int32_t y) {
    ctx.r3.u64 = g; ctx.r4.u64 = img; ctx.r5.u64 = uint64_t(int64_t(x)); ctx.r6.u64 = uint64_t(int64_t(y)); ctx.lr = 0x829FA244u;
    sub_8240D810(ctx, base);
  };
  auto size = [&](uint32_t img, int32_t* w, int32_t* h) {
    ctx.r3.u64 = img; ctx.lr = 0x829FA1C0u; sub_8231C808(ctx, base); *w = int32_t(ctx.r3.u32);
    ctx.r3.u64 = img; ctx.lr = 0x829FA1C8u; sub_8231CB40(ctx, base); *h = int32_t(ctx.r3.u32);
  };
  struct Layer { uint32_t layer, mask; int32_t x, y, w, h; float tx, ty; uint32_t item; };
  static std::vector<Layer> layers;
  layers.clear();
  for (const Item& it : g_items) {
    int32_t bx, by;
    Offset(base, int32_t(REX_LOAD_U32(it.item + 16)), &bx, &by);
    const uint32_t lo = REX_LOAD_U32(it.item), n = uint32_t(int32_t(REX_LOAD_U32(it.item + 4) - lo) / 20);
    for (uint32_t i = 0; i < n; ++i) {
      Layer l{};
      l.layer = lo + 20 * i; l.item = it.item; l.tx = it.tx; l.ty = it.ty;
      const int32_t idx = int32_t(REX_LOAD_U32(l.layer + 16));
      l.mask = Image(base, idx);
      int32_t lx, ly;
      Offset(base, idx, &lx, &ly);
      l.x = int32_t((lx - bx) * scale) / 1200;
      l.y = int32_t((ly - by) * scale) / 1200;
      size(l.mask, &l.w, &l.h);
      layers.push_back(l);
    }
  }
  auto place = [&](const Layer& l) {
    SF(base, g + 8, l.tx); SF(base, g + 12, l.ty);
    for (const Item& it : g_items)
      if (it.item == l.item) { for (int i = 0; i < 4; ++i) REX_STORE_U32(g + 32 + 4 * i, it.clip[i]); break; }
  };
  REX_STORE_U8(g + 104, 1);  // colorize, as the item's draw sets it
  // 1. the masks (normal mode, the item's tint at full alpha: E0C0A0 for item kinds 1-4)
  masking(2, f25, f26);
  REX_STORE_U32(g + 100, 0);
  uint32_t last = 0;
  for (const Layer& l : layers) {
    const uint32_t kind = REX_LOAD_U32(l.item + 24) - 1;
    if (l.item != last) {
      last = l.item;
      if (kind <= 3) color(0xE0, 0xC0, 0xA0, 255); else color(255, 255, 255, 255);
    }
    place(l);
    draw(l.mask, l.x, l.y);
  }
  // 2. the sparkles (additive, white, alpha from Color(f21) and the age)
  masking(3, f25, f26);
  REX_STORE_U32(g + 100, 1);
  const int32_t a0 = Trunc(double(float(f21 * double(LF(base, 0x82001304u)))));
  const double f27 = double(float(double(float(double(a0))) * f23));
  const uint32_t sprite = REX_LOAD_U32(0x82FAE1C8u);
  int32_t sw = 0, sh = 0;
  if (sprite) size(sprite, &sw, &sh);
  const float hw = float(sw / 2), hh = float(sh / 2);
  int32_t alpha = -1;
  for (const Layer& l : layers) {
    const uint32_t lo = REX_LOAD_U32(l.layer), n = uint32_t(int32_t(REX_LOAD_U32(l.layer + 4) - lo) / 12);
    if (!n || !sprite) continue;
    place(l);
    for (uint32_t i = 0; i < n; ++i) {
      const uint32_t s = lo + 12 * i;
      const int32_t age = int32_t(REX_LOAD_U32(s + 8));
      const int32_t a = age < 20 ? Trunc(double(age) * f27 * f24) : age > 80 ? Trunc(double(100 - age) * f27 * f24) : Trunc(f27);
      if (a != alpha) { alpha = a; color(255, 255, 255, a); }
      const float py = float(double(LF(base, s + 4)) * double(l.h) + double(l.y));
      const float px = float(double(float(l.w)) * double(LF(base, s)) + double(l.x));
      draw(sprite, Trunc(double(px - hw)), Trunc(double(py - hh)));
      ++s_sparkles;
    }
  }
  // 3. the clearing rectangles, 4. back to no masking
  masking(1, f22, f26);
  color(255, 255, 255, 255);
  for (const Layer& l : layers) {
    place(l);
    ctx.r3.u64 = g; ctx.r4.u64 = uint64_t(int64_t(l.x - 20)); ctx.r5.u64 = uint64_t(int64_t(l.y - 20));
    ctx.r6.u64 = uint64_t(int64_t(l.w + 40)); ctx.r7.u64 = uint64_t(int64_t(l.h + 40)); ctx.lr = 0x829FA4C0u;
    sub_8240A9D8(ctx, base);
  }
  masking(0, f25, f26);
  for (int i = 0; i < 11; ++i) REX_STORE_U32(g + keep_at[i], keep[i]);
  REX_STORE_U8(g + 104, colorize);
  ++s_flushes; s_items += g_items.size(); s_layers += layers.size();
  if (s_flushes % 600 == 0) Bj3OreBatchReport(s_flushes, s_items, s_layers, s_sparkles);
  g_items.clear();
  ctx = saved;
}
}  // namespace bejeweled3::orebatch
