// bejeweled3-vita (apply_vita_plainblit_native.py, 2026-12-18): native unrotated image draw, the path of every gem,
// shadow, light pass and interface piece.
//   sub_82567320  the D3D image's blit at (x, y): image r4, x f1, y f2, source rect r7, colour r8, mode r9, smooth r10
//   sub_82564738  its vertex builder (done inside, with the vertex code of blit_native_block.h)
//   sub_8240BBA0  Graphics::DrawImage(g r3, image r4, x r5, y r6, source rect r7), unscaled graphics only
//   sub_8240D568  Graphics::DrawImageCel(g r3, image r4, x r5, y r6, column r7, row r8)
// Same checks, state calls, order and vertices as the game's. Anything else (a transform stack, scaled graphics) runs the recompiled body. Off when ux0:data/bejeweled3/nopb.txt exists.
#pragma once
#include <cstdio>
#include <cstring>
#include "bj3_blit_native.h"

REX_EXTERN(sub_8240BBA0);
REX_EXTERN(sub_82567320);

namespace bejeweled3::plain {
using blit::LF;
using blit::SF;

inline bool On() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/nopb.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0 && blit::NativeOn();
}

// sub_82564738: one quad per texture tile, no clipping (the caller clipped the rectangles)
inline void Verts(PPCContext& ctx, uint8_t* base, uint32_t src, uint32_t dst, uint32_t img, float x, float y,
                  const int32_t* rc, uint32_t color) {
  const int32_t x0 = rc[0], y0 = rc[1], x1 = x0 + rc[2], y1 = y0 + rc[3];
  if (x0 >= x1 || y0 >= y1) return;
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 464;
  const uint64_t lr0 = ctx.lr;
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;
  const uint32_t dev = REX_LOAD_U32(dst + 116);
  const float z = LF(base, REX_LOAD_U32(REX_LOAD_U32(dev + 488) + 144) + 32), one = 1.0f;
  float row = y;
  for (int32_t ty = y0; ty < y1;) {
    float col = x;
    int32_t th = 0;
    for (int32_t tx = x0; tx < x1;) {
      REX_STORE_U32(F + 100, uint32_t(y1 - ty));
      REX_STORE_U32(F + 96, uint32_t(x1 - tx));
      blit::TileLookup(ctx, base, src, img, tx, ty, F);
      const uint32_t tex = ctx.r3.u32;
      if (REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(dev + 488) + 176) + 32) != tex) {
        ctx.r3.u64 = dst; ctx.lr = 0x82564834u;
        sub_8255F470(ctx, base);
        ctx.r3.u64 = REX_LOAD_U32(dst + 116); ctx.r4.u64 = 0; ctx.r5.u64 = tex; ctx.lr = 0x8256484Cu;
        sub_82532658(ctx, base);
      }
      const int32_t tw = int32_t(REX_LOAD_U32(F + 96));
      th = int32_t(REX_LOAD_U32(F + 100));
      const float off = LF(base, dst + 4);
      const float l = off + col, t = off + row, r = float(tw) + l, b = float(th) + t;
      const uint32_t u0 = REX_LOAD_U32(F + 120), u1 = REX_LOAD_U32(F + 112), v0 = REX_LOAD_U32(F + 116),
                     v1 = REX_LOAD_U32(F + 104);
      const float X[4] = {l, r, l, r}, Y[4] = {t, t, b, b};
      const uint32_t U[4] = {u0, u1, u0, u1}, V[4] = {v0, v0, v1, v1};
      for (int k = 0; k < 4; ++k) {
        const uint32_t v = F + 160 + 32 * k;
        SF(base, v, X[k]); SF(base, v + 4, Y[k]); SF(base, v + 8, z); SF(base, v + 12, one);
        REX_STORE_U32(v + 16, color); REX_STORE_U32(v + 20, 0);
        REX_STORE_U32(v + 24, U[k]); REX_STORE_U32(v + 28, V[k]);
      }
      if (blit::g_capture) {  // apply_vita_text_cache.py: the drawing is being recorded
        blit::Op op{};
        op.tex = tex; op.sx = op.sy = -off;
        std::memcpy(op.verts, REX_RAW_ADDR(F + 160), 128);
        blit::g_ops.push_back(op);
      }
      const uint32_t f332 = REX_LOAD_U32(REX_LOAD_U32(dst) + 332);
      if (f332 == 0x8255F178u && REX_LOAD_U32(dst + 40) == 32) {
        blit::UvApply(base, REX_LOAD_U32(dst + 116), F + 160);
      } else {
        ctx.r3.u64 = dst; ctx.r4.u64 = 0; ctx.r5.u64 = F + 160; ctx.r6.u64 = 4; ctx.r7.u64 = 452;
        ctx.r8.u64 = REX_LOAD_U32(dst + 40); ctx.r9.u64 = 24; ctx.lr = 0x82564954u;
        REX_CALL_INDIRECT_FUNC(f332);
      }
      blit::AppendQuad(ctx, base, dst, F);
      tx += tw;
      col = float(tw) + col;
    }
    ty += th;
    row = float(th) + row;
  }
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
}

// sub_82567320 without a transform stack
inline void Blt(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t img, float x, float y, const int32_t* rc,
                const uint32_t colp, uint32_t mode, uint32_t smooth) {
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 160;
  const uint64_t lr0 = ctx.lr;
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;
  auto vcall = [&](uint32_t slot) { REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(self) + slot)); };
  do {
    ctx.r3.u64 = self; ctx.lr = 0x8256737Cu;
    sub_8255EA28(ctx, base);
    if ((ctx.r3.u32 & 0xFF) == 0) break;
    uint32_t data;
    if (!blit::FastData(base, self, img, &data)) {
      ctx.r3.u64 = self; ctx.r4.u64 = 0; ctx.r5.u64 = img; ctx.lr = 0x825673A0u;
      vcall(328);
      data = ctx.r3.u32;
    }
    ctx.r3.u64 = self; ctx.r4.u64 = data; ctx.lr = 0x825673BCu;
    vcall(116);
    if ((ctx.r3.u32 & 0xFF) == 0) break;
    ctx.r3.u64 = self; ctx.r4.u64 = mode; ctx.lr = 0x825673D0u;
    sub_82560080(ctx, base);
    const uint32_t src = REX_LOAD_U32(data + 8);
    if (!blit::FastFilter(base, self, 0, smooth)) {
      ctx.r3.u64 = self; ctx.r4.u64 = 0; ctx.r5.u64 = smooth; ctx.lr = 0x825673F0u;
      vcall(264);
    }
    const uint32_t color = (REX_LOAD_U32(colp + 12) << 24) | (uint32_t(REX_LOAD_U8(colp + 3)) << 16) |
                           (uint32_t(REX_LOAD_U8(colp + 7)) << 8) | REX_LOAD_U8(colp + 11);
    const size_t ops0 = blit::g_ops.size();
    Verts(ctx, base, src, self, img, x, y, rc, color);
    if (blit::g_capture)
      for (size_t i = ops0; i < blit::g_ops.size(); ++i) {
        blit::Op& op = blit::g_ops[i];
        op.self = self; op.img = img; op.data = data; op.src = src; op.mode = mode; op.v264 = smooth;
      }
  } while (false);
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
}

inline void LoadRect(uint8_t* base, uint32_t a, int32_t* rc) {
  for (int i = 0; i < 4; ++i) rc[i] = int32_t(REX_LOAD_U32(a + 4 * i));
}

inline bool HookBlt(PPCContext& ctx, uint8_t* base) {  // sub_82567320
  const uint32_t self = ctx.r3.u32;
  if (!On() || REX_LOAD_U32(self + 68) != REX_LOAD_U32(self + 72)) return false;
  int32_t rc[4];
  LoadRect(base, ctx.r7.u32, rc);
  Blt(ctx, base, self, ctx.r4.u32, float(ctx.f1.f64), float(ctx.f2.f64), rc, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32);
  return true;
}

inline int32_t Trunc(float f) { return int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(double(f))))); }

inline bool HookDrawImage(PPCContext& ctx, uint8_t* base) {  // sub_8240BBA0
  const uint32_t g = ctx.r3.u32, img = ctx.r4.u32, rect = ctx.r7.u32;
  if (!On()) return false;
  if (LF(base, g + 16) != 1.0f || LF(base, g + 20) != 1.0f) return false;  // scaled graphics
  const uint32_t dst = REX_LOAD_U32(g + 112);
  if (REX_LOAD_U32(REX_LOAD_U32(dst) + 52) != 0x82567548u) return false;
  int32_t s[4], c[4];
  LoadRect(base, rect, s);
  if (s[0] + s[2] > int32_t(REX_LOAD_U32(img + 44)) || s[1] + s[3] > int32_t(REX_LOAD_U32(img + 48))) return true;
  const int32_t x = Trunc(LF(base, g + 8)) + ctx.r5.s32, y = Trunc(LF(base, g + 12)) + ctx.r6.s32;
  LoadRect(base, g + 32, c);
  // 822DAE88: destination rectangle x clip
  const int32_t l = x > c[0] ? x : c[0], t = y > c[1] ? y : c[1];
  const int32_t r = x + s[2] < c[0] + c[2] ? x + s[2] : c[0] + c[2];
  const int32_t b = y + s[3] < c[1] + c[3] ? y + s[3] : c[1] + c[3];
  if (r - l <= 0 || b - t <= 0) return true;
  const int32_t rc[4] = {s[0] - x + l, s[1] - y + t, r - l, b - t};
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 256;
  const uint64_t lr0 = ctx.lr;
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;
  const uint32_t vt16 = REX_LOAD_U32(REX_LOAD_U32(dst) + 16);
  if (vt16 != 0x8255F700u || REX_LOAD_U32(g + 116) != REX_LOAD_U32(dst + 120)) {
    ctx.r3.u64 = dst; ctx.r4.u64 = g + 116; ctx.lr = 0x8240BCD4u;
    REX_CALL_INDIRECT_FUNC(vt16);
  }
  // 8240BB08: the colour to draw with
  const uint32_t stk0 = REX_LOAD_U32(g + 48), stk1 = REX_LOAD_U32(g + 52);
  const bool pushed = (int32_t(stk1 - stk0) >> 4) != 0, colorize = REX_LOAD_U8(g + 104) != 0;
  const uint32_t colp = pushed ? (colorize ? g + 64 : stk1 - 16) : (colorize ? g + 80 : 0x82AD3C1Cu);
  const uint32_t mode = REX_LOAD_U32(g + 100);
  if (REX_LOAD_U32(dst + 68) == REX_LOAD_U32(dst + 72)) {
    Blt(ctx, base, dst, img, float(l), float(t), rc, colp, mode, 0);
  } else {
    for (int i = 0; i < 4; ++i) REX_STORE_U32(F + 128 + 4 * i, uint32_t(rc[i]));
    ctx.r3.u64 = dst; ctx.r4.u64 = img; ctx.f1.f64 = double(float(l)); ctx.f2.f64 = double(float(t));
    ctx.r7.u64 = F + 128; ctx.r8.u64 = colp; ctx.r9.u64 = mode; ctx.r10.u64 = 0; ctx.lr = 0x82567580u;
    sub_82567320(ctx, base);
  }
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
  return true;
}

inline bool HookDrawCel(PPCContext& ctx, uint8_t* base) {  // sub_8240D568
  if (!On()) return false;
  const uint32_t img = ctx.r4.u32;
  const int32_t col = ctx.r7.s32, row = ctx.r8.s32;
  const int32_t rows = int32_t(REX_LOAD_U32(img + 52)), cols = int32_t(REX_LOAD_U32(img + 56));
  if (row < 0 || col < 0 || row >= rows || col >= cols) return true;
  const int32_t iw = int32_t(REX_LOAD_U32(img + 44)), ih = int32_t(REX_LOAD_U32(img + 48));
  const int32_t w = cols == 1 ? iw : iw / cols, h = rows == 1 ? ih : ih / rows;
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 144;
  const uint64_t lr0 = ctx.lr;
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;
  REX_STORE_U32(F + 80, uint32_t(w * col)); REX_STORE_U32(F + 84, uint32_t(h * row));
  REX_STORE_U32(F + 88, uint32_t(w)); REX_STORE_U32(F + 92, uint32_t(h));
  ctx.r7.u64 = F + 80; ctx.lr = 0x8240D5F8u;
  sub_8240BBA0(ctx, base);  // the hooked entry: the text cache records there
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
  return true;
}
}  // namespace bejeweled3::plain
