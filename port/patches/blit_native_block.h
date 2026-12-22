// bejeweled3-vita (apply_vita_blit_native.py, 2026-12-18): native sub_825652B0, the game's D3D image transformed
// blit's vertex builder (every sprite and text glyph on the menu goes through it). Same inputs, same calls to the
// game's texture tile lookup, texture switch, batch state check, flush and polygon clipper, same vertices in the
// same order into the game's own vertex batch. The 2x3 matrix multiply-add is not fused on the A9 (visual only).
// Off when ux0:data/bejeweled3/noblit.txt exists (the recompiled body runs).
#pragma once
#include "bj3_small_native.h"  // ClipFan (apply_vita_small_native.py)
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

REX_EXTERN(sub_82564040);  // tile lookup: texture for (x, y) of the source, clamps w/h, gives u0 u1 v0 v1
REX_EXTERN(sub_8255F470);  // batch flush
REX_EXTERN(sub_82532658);  // device: set texture stage 0
REX_EXTERN(sub_825646C0);  // polygon clipper: add a vertex
REX_EXTERN(sub_825650A0);  // polygon clipper: draw
REX_EXTERN(sub_825DD3B8);  // free
REX_EXTERN(sub_8255EA28);  // device usable
REX_EXTERN(sub_82560080);  // set draw mode

namespace bejeweled3::blit {
inline bool NativeOn() {
  static const bool on = [] {
#if defined(__vita__)
    if (FILE* f = std::fopen("ux0:data/bejeweled3/noblit.txt", "rb")) { std::fclose(f); return false; }
#endif
    return true;
  }();
  return on;
}
inline bool ClipZoomOn() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/noclipzoom.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0;
}
// The exact shortcuts below (FastData, FastFilter, the tile memo); off when ux0:data/bejeweled3/nofastst.txt exists.
inline bool FastOn() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/nofastst.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0;
}
inline float LF(uint8_t* base, uint32_t a) { uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline void SF(uint8_t* base, uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); REX_STORE_U32(a, v); }
// The texture bound to stage 0, and one sprite into a vertex batch (fxlist_native_block.h, fxdraw_native_block.h).
inline uint32_t BoundTex(uint8_t* base, uint32_t dev) {
  return REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(dev + 488) + 176) + 32);
}

// One sprite's six vertices (two triangles v0 v1 v2, v1 v2 v3), big-endian, 32 bytes each: x y z rhw diffuse
// specular u v.
inline void PutQuad(uint8_t* p, const float* X, const float* Y, float z, float one, uint32_t color, const uint32_t* uv) {
  static constexpr uint32_t kTri[6] = {0, 1, 2, 1, 2, 3};
#if defined(__ARM_NEON)
  uint8x16_t a[4], b[4];
  for (int k = 0; k < 4; ++k) {
    float32x4_t v = vdupq_n_f32(one);
    v = vsetq_lane_f32(X[k], v, 0); v = vsetq_lane_f32(Y[k], v, 1); v = vsetq_lane_f32(z, v, 2);
    a[k] = vrev32q_u8(vreinterpretq_u8_f32(v));
    uint32x4_t w = vcombine_u32(vset_lane_u32(__builtin_bswap32(color), vdup_n_u32(0), 0), vld1_u32(uv + 2 * k));
    b[k] = vreinterpretq_u8_u32(w);
  }
  for (uint32_t i = 0; i < 6; ++i) { vst1q_u8(p + 32 * i, a[kTri[i]]); vst1q_u8(p + 32 * i + 16, b[kTri[i]]); }
#else
  uint32_t v[4][8];
  auto W = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); return __builtin_bswap32(u); };
  for (int k = 0; k < 4; ++k) {
    v[k][0] = W(X[k]); v[k][1] = W(Y[k]); v[k][2] = W(z); v[k][3] = W(one);
    v[k][4] = __builtin_bswap32(color); v[k][5] = 0; v[k][6] = uv[2 * k]; v[k][7] = uv[2 * k + 1];
  }
  for (uint32_t i = 0; i < 6; ++i) std::memcpy(p + 32 * i, v[kTri[i]], 32);
#endif
}

inline float Fused(float a, float b, float c) { return float(double(a) * double(b) + double(c)); }

// Capture of the blits made while the text cache records a string (text_cache_block.h): per blit the state the
// replay must set again and the 4 vertices as built (before the texture-coordinate transform).
struct Op {
  uint32_t self, img, data, src, mode, v264, tex;
  float sx, sy;    // subtracted from the corners after the matrix and the position
  uint32_t clip;   // the caller gave a clip rectangle
  uint8_t verts[128];
};
inline bool g_capture = false;
inline bool g_capture_bad = false;
inline std::vector<Op> g_ops;
inline uint32_t g_capture_tiles = 0;

// sub_825328B8 for stage 0 (a read): the texture-coordinate transform; false = none.
inline bool UvXform(uint8_t* base, uint32_t dev, float* o, float* s, float* t) {
  const uint32_t d = REX_LOAD_U32(dev + 488);
  const uint32_t a = REX_LOAD_U32(d + 224);
  o[0] = LF(base, a + 40); o[1] = LF(base, a + 44);
  if (!(LF(base, a + 32) >= LF(base, 0x820012FCu))) return false;
  const uint32_t b = REX_LOAD_U32(d + 240);
  s[0] = LF(base, b + 32); s[1] = LF(base, b + 36); t[0] = LF(base, b + 40); t[1] = LF(base, b + 44);
  return true;
}
// sub_8255F178 (the image's vt+332) on 4 vertices of 32 bytes at guest address v.
inline void UvApply(uint8_t* base, uint32_t dev, uint32_t v) {
  float o[2], s[2], t[2];
  if (!UvXform(base, dev, o, s, t)) return;
  for (int k = 0; k < 4; ++k) {
    const uint32_t a = v + 32 * k + 24;
    const float u = LF(base, a), w = LF(base, a + 4);
    SF(base, a, ((u * s[0]) + o[0]) + (w * t[0]));
    SF(base, a + 4, ((s[1] * u) + o[1]) + (t[1] * w));
  }
}

// The unclipped tail of the vertex builder: 6 vertices (two triangles) from the 4 at guest F+160 into the image's
// batch, flushing as the original does.
inline void AppendQuad(PPCContext& ctx, uint8_t* base, uint32_t dst, uint32_t F) {
  uint32_t cap = REX_LOAD_U32(dst + 92);
  const uint32_t fmt = REX_LOAD_U32(dst + 40), stride = REX_LOAD_U32(dst + 44);
  if (cap < 6) {
    ctx.r3.u64 = dst; ctx.lr = 0x82565854u;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
    ctx.r3.u64 = dst; ctx.r4.u64 = 5; ctx.r5.u64 = 2; ctx.r6.u64 = F + 160;
    ctx.r7.u64 = fmt; ctx.r8.u64 = stride; ctx.lr = 0x8256587Cu;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 308));
  } else {
    if (cap - REX_LOAD_U32(dst + 88) < 6) {
      ctx.r3.u64 = dst; ctx.lr = 0x8256573Cu;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
    }
    const uint32_t buf = REX_LOAD_U32(dst + 84), n = REX_LOAD_U32(dst + 88);
    static constexpr uint32_t kTri[6] = {0, 1, 2, 1, 2, 3};  // two triangles: v0 v1 v2, v1 v2 v3
    for (uint32_t i = 0; i < 6; ++i)
      std::memcpy(REX_RAW_ADDR(buf + 32 * (n + i)), REX_RAW_ADDR(F + 160 + 32 * kTri[i]), 32);
    REX_STORE_U32(dst + 88, n + 6);
    if (n + 6 + 3 > REX_LOAD_U32(dst + 92)) {
      ctx.r3.u64 = dst; ctx.lr = 0x82565908u;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
    }
  }
}

// A 32-entry memo of sub_82564040 (the texture tile lookup: six integer divides, software on the A9; animated sprites
// cycle through the cels of a strip, so one entry is not enough). Its outputs (the
// tile's width and height left at F+96/F+100, texture coordinates at F+120, F+116, F+112, F+104, the tile's texture
// in r3) depend only on the inputs in the key and the tile entry's +0/+16/+20, checked again on a hit.
struct TileMemo {
  bool valid = false;
  uint32_t key[13];
  uint32_t entry, e0, e16, e20;
  uint32_t out[6], ret;
};
inline TileMemo g_tile[32];
inline void TileLookup(PPCContext& ctx, uint8_t* base, uint32_t src, uint32_t img, int32_t tx, int32_t ty, uint32_t F) {
  const uint32_t flags = REX_LOAD_U32(src + 268);
  const uint32_t key[13] = {src, img, uint32_t(tx), uint32_t(ty), REX_LOAD_U32(F + 96), REX_LOAD_U32(F + 100), flags,
                            REX_LOAD_U32(src + 236), REX_LOAD_U32(src + 232), REX_LOAD_U32(src + 224),
                            REX_LOAD_U32(src + 4), REX_LOAD_U32(img + 44), REX_LOAD_U32(img + 48)};
  static constexpr uint32_t kOut[6] = {96, 100, 120, 116, 112, 104};
  TileMemo& m = g_tile[((src >> 4) ^ uint32_t(tx) * 7u ^ uint32_t(ty) * 13u) & 31u];
  if (FastOn() && m.valid && std::memcmp(m.key, key, sizeof key) == 0 && REX_LOAD_U32(m.entry) == m.e0 &&
      REX_LOAD_U32(m.entry + 16) == m.e16 && REX_LOAD_U32(m.entry + 20) == m.e20) {
    for (int i = 0; i < 6; ++i) REX_STORE_U32(F + kOut[i], m.out[i]);
    ctx.r3.u64 = m.ret;
    return;
  }
  REX_STORE_U32(F + 92, F + 104);
  REX_STORE_U32(F + 84, F + 112);
  ctx.r3.u64 = src; ctx.r4.u64 = img; ctx.r5.s64 = tx; ctx.r6.s64 = ty;
  ctx.r7.u64 = F + 96; ctx.r8.u64 = F + 100; ctx.r9.u64 = F + 120; ctx.r10.u64 = F + 116;
  ctx.lr = 0x825653F8u;
  sub_82564040(ctx, base);
  const int32_t tile_h = int32_t(key[7]), tile_w = int32_t(key[8]);
  if ((flags & 0x60u) != 0 || tile_h <= 0 || tile_w <= 0) { m.valid = false; return; }
  std::memcpy(m.key, key, sizeof key);
  m.entry = key[10] + uint32_t((ty / tile_h) * int32_t(key[9]) + tx / tile_w) * 24u;
  m.e0 = REX_LOAD_U32(m.entry); m.e16 = REX_LOAD_U32(m.entry + 16); m.e20 = REX_LOAD_U32(m.entry + 20);
  for (int i = 0; i < 6; ++i) m.out[i] = REX_LOAD_U32(F + kOut[i]);
  m.ret = ctx.r3.u32;
  m.valid = true;
}

// The vertex builder proper. m: the first two rows of the 3x3 matrix; center: the caller's flag (byte at sp+103).
inline void VertCore(PPCContext& ctx, uint8_t* base, uint32_t src, uint32_t dst, uint32_t img, float x, float y,
                     const float* m, uint32_t rect, uint32_t colp, uint32_t clip, bool center) {
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 3808;
  const uint64_t lr0 = ctx.lr;
  const int32_t x0 = int32_t(REX_LOAD_U32(rect)), y0 = int32_t(REX_LOAD_U32(rect + 4));
  const int32_t w = int32_t(REX_LOAD_U32(rect + 8)), h = int32_t(REX_LOAD_U32(rect + 12));
  const int32_t x1 = x0 + w, y1 = y0 + h;
  const float c0 = LF(base, 0x820007B4u), one = LF(base, 0x820014F0u);
  float base_x = -LF(base, dst + 4), off_x = c0, off_y = c0;
  if (center) {  // centred on (x, y)
    const float half = LF(base, 0x820012FCu);
    base_x = c0;
    off_x = float(double(-w)) * half;
    off_y = float(double(-h)) * half;
  }
  const uint32_t color = (REX_LOAD_U32(colp + 12) << 24) | (uint32_t(REX_LOAD_U8(colp + 3)) << 16) |
                         (uint32_t(REX_LOAD_U8(colp + 7)) << 8) | REX_LOAD_U8(colp + 11);
  if (x0 >= x1 || y0 >= y1) return;
  const uint32_t dev = REX_LOAD_U32(dst + 116);
  const float z = LF(base, REX_LOAD_U32(REX_LOAD_U32(dev + 488) + 144) + 32);
  const float sx = base_x - x, sy = base_x - y;
  const float m0 = m[0], m1 = m[1], m2 = m[2], m3 = m[3], m4 = m[4], m5 = m[5];
  REX_STORE_U32(F, sp0);  // back chain
  ctx.r1.u32 = F;
  float row_y = off_y;
  for (int32_t ty = y0; ty < y1;) {
    float col_x = off_x, next_row_y = row_y;
    int32_t th = 0;
    for (int32_t tx = x0; tx < x1;) {
      REX_STORE_U32(F + 100, uint32_t(y1 - ty));
      REX_STORE_U32(F + 96, uint32_t(x1 - tx));
      TileLookup(ctx, base, src, img, tx, ty, F);
      const uint32_t tex = ctx.r3.u32;
      const uint32_t cur = REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(dev + 488) + 176) + 32);
      if (cur != tex) {
        ctx.r3.u64 = dst; ctx.lr = 0x82565438u;
        sub_8255F470(ctx, base);
        ctx.r3.u64 = REX_LOAD_U32(dst + 116); ctx.r4.u64 = 0; ctx.r5.u64 = tex; ctx.lr = 0x82565448u;
        sub_82532658(ctx, base);
      }
      const int32_t tw = int32_t(REX_LOAD_U32(F + 96));
      th = int32_t(REX_LOAD_U32(F + 100));
      const float bot = float(double(th)) + row_y;
      const float right = float(double(tw)) + col_x;
      const float px[4] = {col_x, right, col_x, right};
      const float py[4] = {row_y, row_y, bot, bot};
      float X[4], Y[4];
      for (int k = 0; k < 4; ++k) {
        X[k] = (Fused(m1, py[k], m0 * px[k]) + m2) - sx;
        Y[k] = (Fused(m4, py[k], m3 * px[k]) + m5) - sy;
      }
      const float u0 = LF(base, F + 120), u1 = LF(base, F + 112), v0 = LF(base, F + 116), v1 = LF(base, F + 104);
      const float U[4] = {u0, u1, u0, u1}, V[4] = {v0, v0, v1, v1};
      // vertices 0 1 2 3 at F+160, +192, +224, +256: x y z rhw diffuse specular u v
      for (int k = 0; k < 4; ++k) {
        const uint32_t v = F + 160 + 32 * k;
        SF(base, v, X[k]); SF(base, v + 4, Y[k]); SF(base, v + 8, z); SF(base, v + 12, one);
        REX_STORE_U32(v + 16, color); REX_STORE_U32(v + 20, 0);
        SF(base, v + 24, U[k]); SF(base, v + 28, V[k]);
      }
      bool clipped = false;
      if (clip) {
        const int32_t cx = int32_t(REX_LOAD_U32(clip)), cy = int32_t(REX_LOAD_U32(clip + 4));
        const int32_t cw = int32_t(REX_LOAD_U32(clip + 8)), ch = int32_t(REX_LOAD_U32(clip + 12));
        if (!(cx == 0 && cy == 0 && cw == int32_t(REX_LOAD_U32(dst + 56)) && ch == int32_t(REX_LOAD_U32(dst + 60)))) {
          const float l = float(double(cx)), r = float(double(cx + cw)), t = float(double(cy)),
                      b = float(double(cy + ch));
          for (int k = 0; k < 4 && !clipped; ++k)
            if (X[k] < l || X[k] >= r || Y[k] < t || Y[k] >= b) clipped = true;
        }
      }
      if (g_capture) {
        if (clipped || ++g_capture_tiles > 1) g_capture_bad = true;
        else { Op op{}; op.tex = tex; op.sx = base_x; op.sy = base_x; op.clip = clip ? 1u : 0u; std::memcpy(op.verts, REX_RAW_ADDR(F + 160), 128); g_ops.push_back(op); }
      }
      const uint32_t vt = REX_LOAD_U32(dst);
      const uint32_t f332 = REX_LOAD_U32(vt + 332);
      if (f332 == 0x8255F178u && REX_LOAD_U32(dst + 40) == 32) {
        UvApply(base, REX_LOAD_U32(dst + 116), F + 160);  // the original's call, native
      } else {
        ctx.r3.u64 = dst; ctx.r4.u64 = 0; ctx.r5.u64 = F + 160; ctx.r6.u64 = 4; ctx.r7.u64 = 452;
        ctx.r8.u64 = REX_LOAD_U32(dst + 40); ctx.r9.u64 = 24; ctx.lr = 0x825656F4u;
        REX_CALL_INDIRECT_FUNC(f332);
      }
      if (!clipped) {
        AppendQuad(ctx, base, dst, F);
      } else if (::bejeweled3::small::On() && REX_LOAD_U32(dst + 40) == 32 && REX_LOAD_U32(dst + 92) >= 64) {
        uint32_t c[4][8];
        static constexpr uint32_t kAt[4] = {160, 192, 256, 224};
        for (int k = 0; k < 4; ++k) std::memcpy(c[k], REX_RAW_ADDR(F + kAt[k]), 32);
        ::bejeweled3::small::ClipFan(ctx, base, dst, clip, c, 4);
      } else {
        // the game's polygon clipper: a 100-vertex list on the frame (as the original lays it out)
        for (uint32_t e = F + 356; e < F + 356 + 3200; e += 32) {
          SF(base, e + 20, c0); REX_STORE_U32(e + 28, 0); SF(base, e + 24, one); REX_STORE_U32(e + 32, 0);
        }
        REX_STORE_U32(F + 3568, F + 368); REX_STORE_U32(F + 3572, 0); REX_STORE_U32(F + 3576, 100);
        static constexpr uint32_t kOrder[4] = {160, 192, 256, 224};
        for (uint32_t o : kOrder) {
          ctx.r3.u64 = F + 368; ctx.r4.u64 = F + o; ctx.lr = 0x825658C8u;
          sub_825646C0(ctx, base);
        }
        ctx.r3.u64 = dst; ctx.r4.u64 = clip; ctx.r5.u64 = F + 368; ctx.lr = 0x825658F8u;
        sub_825650A0(ctx, base);
        const uint32_t p = REX_LOAD_U32(F + 3568);
        if (p != F + 368) { ctx.r3.u64 = p; ctx.lr = 0x82565908u; sub_825DD3B8(ctx, base); }
      }
      next_row_y = bot;
      col_x = right;
      tx += tw;
    }
    row_y = next_row_y;
    ty += th;
  }
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
}

// sub_825652B0 itself.
inline bool VertBuild(PPCContext& ctx, uint8_t* base) {
  if (!NativeOn()) return false;
  const uint32_t M = ctx.r7.u32;
  float m[6];
  for (int i = 0; i < 6; ++i) m[i] = LF(base, M + 4 * i);
  VertCore(ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, float(ctx.f1.f64), float(ctx.f2.f64), m, ctx.r8.u32,
           ctx.r9.u32, ctx.r10.u32, REX_LOAD_U8(ctx.r1.u32 + 103) != 0);
  return true;
}

// 3x3 row-major product a x b (sub_822DFF80; its multiply-adds are not fused here).
inline void Mul33(float* out, const float* a, const float* b) {
  float r[9];
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      r[3 * i + j] = float(double(a[3 * i]) * b[j] + double(a[3 * i + 1]) * b[3 + j] + double(a[3 * i + 2]) * b[6 + j]);
  std::memcpy(out, r, sizeof r);
}

// Exact shortcuts for two of the blit's state calls (2026-12-18, NATIVE_GFX_PLAN.md status log): when every state
// they would set already holds the value (the guest setters then do nothing), the guest call is skipped. Any other
// case, or a different vtable, calls the guest as before. Off when ux0:data/bejeweled3/nofastst.txt exists.
// sub_8246B260 for a type-3 value (4 floats) against a state's pending values (state+28: type, then +32..+44).
inline bool Same4(uint8_t* base, uint32_t st, const float* v) {
  for (int i = 0; i < 4; ++i)
    if (!(LF(base, st + 32 + 4 * i) == v[i])) return false;
  return true;
}
// The image's vt+264 (sub_8255FA30): sampler states 20, 16, 24 of the stage through the checked setter sub_8255EF98
// (get sub_82531F68: [[dev+392] + state*16] + stage*148 + 32).
inline bool FastFilter(uint8_t* base, uint32_t self, uint32_t stage, uint32_t smooth) {
  if (!FastOn() || REX_LOAD_U32(REX_LOAD_U32(self) + 264) != 0x8255FA30u) return false;
  const uint32_t tbl = REX_LOAD_U32(REX_LOAD_U32(self + 116) + 392);
  const uint32_t v = (smooth & 0xFF) != 0 ? 1u : 0u;
  static constexpr uint32_t kStates[3] = {20, 16, 24};
  for (uint32_t s : kStates)
    if (REX_LOAD_U32(REX_LOAD_U32(tbl + s * 16) + stage * 148 + 32) != v) return false;
  return true;
}
// The image's vt+328 (sub_8255EFF8) for stage 0: the texture-coordinate transform of an atlas piece through
// sub_825327D8 (two sub_8246C978 sets: [[dev+488]+224] and [[dev+488]+240]), or the cleared one for a whole texture.
inline bool FastData(uint8_t* base, uint32_t self, uint32_t img, uint32_t* out) {
  if (!FastOn() || img == 0 || REX_LOAD_U32(REX_LOAD_U32(self) + 328) != 0x8255EFF8u) return false;
  const uint32_t d = REX_LOAD_U32(REX_LOAD_U32(self + 116) + 488);
  const float zero = LF(base, 0x820007B4u), one = LF(base, 0x820014F0u);
  const uint32_t T = REX_LOAD_U32(img + 64);
  if (T == 0) {
    const float v[4] = {zero, zero, zero, zero};
    if (!Same4(base, REX_LOAD_U32(d + 224), v)) return false;
    *out = img;
    return true;
  }
  auto I2F = [](uint32_t u) { return double(float(double(int32_t(u)))); };
  const double fy = I2F(REX_LOAD_U32(img + 72)), fH = I2F(REX_LOAD_U32(T + 48)), fx = I2F(REX_LOAD_U32(img + 68));
  const double fx2 = I2F(REX_LOAD_U32(img + 76)), fW = I2F(REX_LOAD_U32(T + 44)), fy2 = I2F(REX_LOAD_U32(img + 80));
  const double a = REX_FDIVS(fy, fH), b = REX_FDIVS(fy2, fH), c = REX_FDIVS(fx, fW), dd = REX_FDIVS(fx2, fW);
  const float ba = float(REX_FSUBS(b, a)), dc = float(REX_FSUBS(dd, c));
  const float v1[4] = {one, zero, float(c), float(a)};
  float v2[4];
  if (b < a) { v2[0] = zero; v2[1] = ba; v2[2] = dc; v2[3] = zero; }
  else { v2[0] = dc; v2[1] = zero; v2[2] = zero; v2[3] = ba; }
  if (!Same4(base, REX_LOAD_U32(d + 224), v1) || !Same4(base, REX_LOAD_U32(d + 240), v2)) return false;
  *out = T;
  return true;
}

// sub_825661E0: the D3D image's transformed blit (this r3, image r4, clip r5, colour r6, draw mode r7, source rect
// r8, matrix r9, smooth r10, x f1, y f2, centre flag at sp+103). The game's checks and state calls are made as in the
// original; the matrix work is native and the vertex builder is called directly.
inline bool XformBlit(PPCContext& ctx, uint8_t* base) {
  if (!NativeOn()) return false;
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 480;
  const uint32_t self = ctx.r3.u32, img = ctx.r4.u32, colp = ctx.r6.u32, mode = ctx.r7.u32,
                 rect = ctx.r8.u32, Mp = ctx.r9.u32, smooth = ctx.r10.u32;
  const float x = float(ctx.f1.f64), y = float(ctx.f2.f64);
  uint32_t clip = ctx.r5.u32;  // a zoomed copy at F + 400 (see below)
  const bool center = REX_LOAD_U8(sp0 + 103) != 0;
  const uint64_t lr0 = ctx.lr;
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;
  auto vcall = [&](uint32_t slot) { REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(self) + slot)); };
  do {
    ctx.r3.u64 = self; ctx.lr = 0x82566220u;
    sub_8255EA28(ctx, base);
    if ((ctx.r3.u32 & 0xFF) == 0) break;
    uint32_t data;
    if (!FastData(base, self, img, &data)) {
      ctx.r3.u64 = self; ctx.r4.u64 = 0; ctx.r5.u64 = img; ctx.lr = 0x8256623Cu;
      vcall(328);
      data = ctx.r3.u32;
    }
    ctx.r3.u64 = self; ctx.r4.u64 = data; ctx.lr = 0x82566254u;
    vcall(116);
    if ((ctx.r3.u32 & 0xFF) == 0) break;
    bool big = false;
    if (mode == 0 && REX_LOAD_U8(data + 106) == 0 && int32_t(REX_LOAD_U32(colp + 12)) >= 255 &&
        int32_t(REX_LOAD_U32(img + 48) * REX_LOAD_U32(img + 44)) > 40000) {
      ctx.r3.u64 = self; ctx.r4.u64 = 2; ctx.r5.u64 = 1; ctx.lr = 0x825662C8u;
      vcall(192);
      big = true;
    }
    ctx.r3.u64 = self; ctx.r4.u64 = mode; ctx.lr = 0x825662D4u;
    sub_82560080(ctx, base);
    const uint32_t src = REX_LOAD_U32(data + 8);
    float B[9], R[9];
    for (int i = 0; i < 9; ++i) B[i] = LF(base, Mp + 4 * i);
    float vx = x, vy = y;
    bool vcenter = center;
    if (REX_LOAD_U32(self + 68) != REX_LOAD_U32(self + 72)) {
      if (!FastFilter(base, self, 0, 1)) {
        ctx.r3.u64 = self; ctx.r4.u64 = 0; ctx.r5.u64 = 1; ctx.lr = 0x82566300u;
        vcall(264);
      }
      const uint32_t top = REX_LOAD_U32(self + 72) - 36;
      float T[9];
      for (int i = 0; i < 9; ++i) T[i] = LF(base, top + 4 * i);
      // 2026-12-22 (fourth list, item 3): a dialog zooming in or out (the stack's top: scale and offset only) moved and
      // sized the pictures but not the clip rectangle, so How to Play's three examples were cut by their unzoomed
      // boxes. The clip goes through the same scale and offset (visual only; a copy in this frame, the caller's
      // rectangle is not changed). Off: noclipzoom.txt.
      if (clip && T[1] == 0.0f && T[3] == 0.0f && T[6] == 0.0f && T[7] == 0.0f && T[8] == 1.0f && T[0] > 0.0f && T[4] > 0.0f &&
          (T[0] != 1.0f || T[4] != 1.0f) && ClipZoomOn()) {
        const float cx = float(int32_t(REX_LOAD_U32(clip))), cy = float(int32_t(REX_LOAD_U32(clip + 4)));
        const float cr = cx + float(int32_t(REX_LOAD_U32(clip + 8))), cb = cy + float(int32_t(REX_LOAD_U32(clip + 12)));
        const int32_t l = int32_t(std::floor(cx * T[0] + T[2])), t = int32_t(std::floor(cy * T[4] + T[5]));
        const int32_t r = int32_t(std::ceil(cr * T[0] + T[2])), b = int32_t(std::ceil(cb * T[4] + T[5]));
        REX_STORE_U32(F + 400, uint32_t(l)); REX_STORE_U32(F + 404, uint32_t(t));
        REX_STORE_U32(F + 408, uint32_t(r - l)); REX_STORE_U32(F + 412, uint32_t(b - t));
        clip = F + 400;
      }
      const float c0 = LF(base, 0x820007B4u);
      if (x == c0 && y == c0) {
        Mul33(R, T, B);
      } else {
        const float one = LF(base, 0x820014F0u);
        float I[9] = {one, c0, c0, c0, one, c0, c0, c0, one};
        if (center) {
          const float half = LF(base, 0x820012FCu);
          I[2] = float(double(float(double(-int32_t(REX_LOAD_U32(rect + 8))))) * half + I[2]);
          I[5] = float(double(float(double(-int32_t(REX_LOAD_U32(rect + 12))))) * half + I[5]);
        }
        float P[9];
        Mul33(P, B, I);
        P[2] += x;
        P[5] += y;
        Mul33(R, T, P);
        vx = c0; vy = c0; vcenter = false;
      }
    } else {
      if (!FastFilter(base, self, 0, smooth)) {
        ctx.r3.u64 = self; ctx.r4.u64 = 0; ctx.r5.u64 = smooth; ctx.lr = 0x82566498u;
        vcall(264);
      }
      std::memcpy(R, B, sizeof R);
    }
    ctx.lr = 0x825664CCu;
    const size_t ops0 = g_ops.size();
    if (g_capture) g_capture_tiles = 0;
    VertCore(ctx, base, src, self, img, vx, vy, R, rect, colp, clip, vcenter);
    if (g_capture) {
      if (big || g_ops.size() != ops0 + 1) g_capture_bad = true;
      else {
        Op& op = g_ops.back();
        op.self = self; op.img = img; op.data = data; op.src = src; op.mode = mode;
        op.v264 = (REX_LOAD_U32(self + 68) != REX_LOAD_U32(self + 72)) ? 1u : smooth;
      }
    }
    if (big) {
      ctx.r3.u64 = self; ctx.r4.u64 = 0xFFFF; ctx.r5.u64 = 0xFFFF; ctx.lr = 0x825664F4u;
      vcall(192);
    }
  } while (false);
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
  return true;
}
}  // namespace bejeweled3::blit
