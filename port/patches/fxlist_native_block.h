// bejeweled3-vita (apply_vita_fxlist_native.py, 2026-12-18): native sub_829E0E60, the board effects manager's list
// draw (vt+328: this r3, list r4 = 3..6, graphics r5, layer r6). Lists 5 and 6 are the flame-gem auras (~740 effects
// walked a frame with two flame gems). Same effects, order, colours, matrices and vertices as the game's chain
// (829500E0 / 829CB820 -> 8240C508 -> 82566E58 -> 825661E0 -> 825652B0), written straight into the image's own vertex
// batch. The first sprite of every image, clipped sprites and images of more than one texture tile go through the
// game's own draw call, which sets the device state the following sprites rely on. Sprites without rotation are the
// game's scaled rectangles (829CB350 -> 8240C0A0 -> 825670A8: whole-pixel position and size), also written directly.
// The gem-follow offset is added to and subtracted from the effect's position with the original's float operations,
// so positions stay bit-exact. Per gem, the visibility curve and the board offsets are read once a call, not per
// effect. Rotation uses a float sine/cosine (visual only).
// Off when ux0:data/bejeweled3/nofxl.txt exists (the recompiled body runs). Needs bj3fxthin (apply_vita_fx_thin.py).
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif
#include "bj3_blit_native.h"

REX_EXTERN(sub_8240C508);  // Graphics::DrawImageMatrix
REX_EXTERN(sub_829500E0);  // draw rotated/scaled, centred
REX_EXTERN(sub_829CB820);  // DrawImageTransform
REX_EXTERN(sub_8243AD30);  // Transform ctor
REX_EXTERN(sub_8243AFE8);  // Transform::Scale
REX_EXTERN(sub_8243AF58);  // Transform::RotateRad
REX_EXTERN(sub_82420BD8);  // CurvedVal::GetOutVal

namespace bejeweled3::fxl {
using blit::LF;
using blit::SF;
using blit::BoundTex;
using blit::PutQuad;

inline bool On() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/nofxl.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0;
}

// sine and cosine of a float angle, error below 1e-6 for the angles the effects use
inline void SinCos(float a, float* s, float* c) {
  if (!(std::fabs(a) < 8192.0f)) { *s = std::sin(a); *c = std::cos(a); return; }
  const float q = a * 0.636619772f;
  const int32_t n = int32_t(q + (q >= 0 ? 0.5f : -0.5f));
  const float fn = float(n);
  const float r = ((a - fn * 1.5703125f) - fn * 4.837512969970703125e-4f) - fn * 7.549789948768648e-8f;
  const float z = r * r;
  const float sr = ((-1.9515295891e-4f * z + 8.3321608736e-3f) * z - 1.6666654611e-1f) * z * r + r;
  const float cr = ((2.443315711809948e-5f * z - 1.388731625493765e-3f) * z + 4.166664568298827e-2f) * z * z - 0.5f * z + 1.0f;
  switch (n & 3) {
    case 0: *s = sr; *c = cr; break;
    case 1: *s = cr; *c = -sr; break;
    case 2: *s = -sr; *c = -cr; break;
    default: *s = -cr; *c = sr; break;
  }
}

// fctiwz + the low word
inline int32_t Trunc(float f) {
  if (f >= 2147483648.0f) return 0x7FFFFFFF;
  if (!(f > -2147483648.0f)) return int32_t(0x80000000u);
  return int32_t(f);
}

struct Gem { uint32_t gem; bool visible; float x, y; };
struct Cel { uint8_t state; int32_t rect[4]; float hw, hh; uint32_t uv[8]; };  // state: 0 unknown, 1 ready, 2 guest path

struct Batch {
  uint32_t img = 0, tex = 0;  // the image whose device state is set (0 = none), its bound texture
  uint32_t src = 0;
  bool smooth = false;  // the filter that is set
  Cel cel[64];
  void Drop() { img = 0; }
};

inline bool Draw(PPCContext& ctx, uint8_t* base) {
  if (!On() || !blit::NativeOn() || blit::g_capture) return false;
  const uint32_t self = ctx.r3.u32, list = ctx.r4.u32, g = ctx.r5.u32, layer = ctx.r6.u32 & 0xFF;
  if (list < 3 || list > 6) return false;
  const uint32_t sp0 = ctx.r1.u32, F = sp0 - 768;
  const uint64_t lr0 = ctx.lr;
  // frame: +80..+127 the tile lookup's (TileLookup), +128 matrix, +176 source rect, +256 a Transform, +384 vertices
  REX_STORE_U32(F, sp0);
  ctx.r1.u32 = F;

  const bool cels = list == 4 || list == 6;
  const float one = 1.0f;
  const float f580 = LF(base, self + 580);
  const uint32_t board = REX_LOAD_U32(self + 160);
  const float fade = board ? (one - LF(base, board + 4728)) * f580 : f580;
  REX_STORE_U32(g + 100, list >= 5 ? 1u : 0u);  // 82409BB0: draw mode, additive for 5 and 6
  int32_t shift = 0;
  if (board && REX_LOAD_U32(board + 4720) == self) {
    ctx.r3.u64 = board + 11056; ctx.lr = 0x829E0EFCu;
    sub_82420BD8(ctx, base);
    shift = int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(ctx.f1.f64))));
  }
  const float fshift = float(shift);
  const uint32_t lo = self + 160 + list * 16 + 4, hi = lo + 4;
  const float kPos = LF(base, 0x822777CCu), kAlpha = LF(base, 0x822779F0u);  // 1/1200, 200
  const uint32_t app = REX_LOAD_U32(0x82FB23DCu);

  Gem gems[8] = {};
  static Batch bt;  // main thread only (the cel table is too large for the stack)
  bt.Drop();

  // the destination image and the clip, as the blit reads them
  const uint32_t dst = REX_LOAD_U32(g + 112);
  const uint32_t clip = g + 32;
  const int32_t cx = int32_t(REX_LOAD_U32(clip)), cy = int32_t(REX_LOAD_U32(clip + 4));
  const int32_t cw = int32_t(REX_LOAD_U32(clip + 8)), ch = int32_t(REX_LOAD_U32(clip + 12));
  const bool clip_all = cx == 0 && cy == 0 && cw == int32_t(REX_LOAD_U32(dst + 56)) && ch == int32_t(REX_LOAD_U32(dst + 60));
  const float cl = float(cx), cr = float(cx + cw), ct = float(cy), cb = float(cy + ch);
  const float gx = LF(base, g + 8), gy = LF(base, g + 12);
  const uint32_t stk0 = REX_LOAD_U32(g + 48), stk1 = REX_LOAD_U32(g + 52);
  const bool pushed = int32_t(stk1 - stk0) >> 4 != 0;
  int32_t top[4] = {};
  if (pushed) for (int i = 0; i < 4; ++i) top[i] = int32_t(REX_LOAD_U32(stk1 - 16 + 4 * i));

  // the effect's colour: own = what goes to g+80, out = what is drawn (g+64: own x the pushed colour, 8240B9F0)
  auto color = [&](uint32_t e, int32_t* own, int32_t* out) {
    for (int i = 0; i < 3; ++i) own[i] = int32_t(REX_LOAD_U32(e + 112 + 4 * i));
    if (cels) {
      own[3] = Trunc(float(int32_t(REX_LOAD_U32(e + 124))) * f580);
    } else {
      float a = LF(base, e + 76);
      if (a > one) a = one;
      own[3] = Trunc((a * fade) * kAlpha);
    }
    if (bj3fxthin::Thinned(list)) own[3] = int32_t(bj3fxthin::Alpha(list, uint32_t(own[3] > 0 ? own[3] : 0)));
    for (int i = 0; i < 4; ++i) {
      if (!pushed) { out[i] = own[i]; continue; }
      const int32_t v = int32_t(uint32_t(own[i]) * uint32_t(top[i])) / 255;
      out[i] = v > 255 ? 255 : v;
    }
  };
  auto commit = [&](const int32_t* own, const int32_t* out) {  // 82409BC0(1) + 8240BB58
    REX_STORE_U8(g + 104, 1);
    for (int i = 0; i < 4; ++i) { REX_STORE_U32(g + 80 + 4 * i, uint32_t(own[i])); REX_STORE_U32(g + 64 + 4 * i, uint32_t(out[i])); }
  };

  const bool smooth_rot = REX_LOAD_U8(g + 107) != 0, smooth_flat = REX_LOAD_U8(g + 105) == 0;
  const bool unscaled = LF(base, g + 16) == 1.0f && LF(base, g + 20) == 1.0f;
  const float doff = LF(base, dst + 4);  // the image's pixel offset
  const int32_t gix = Trunc(gx), giy = Trunc(gy);
  auto cel_rect = [&](uint32_t img, int32_t idx, int32_t* r) {
    const int32_t iw = int32_t(REX_LOAD_U32(img + 44)), ih = int32_t(REX_LOAD_U32(img + 48));
    if (!cels) { r[0] = r[1] = 0; r[2] = iw; r[3] = ih; return; }
    const int32_t rows = int32_t(REX_LOAD_U32(img + 52)), cols = int32_t(REX_LOAD_U32(img + 56));
    r[2] = iw / cols; r[3] = ih / rows; r[0] = (idx - idx / cols * cols) * r[2]; r[1] = idx / cols * r[3];
  };
  // after a draw by the game: may the next sprites of this image be written directly?
  auto capture = [&](uint32_t img, bool smooth) {
    const uint32_t dev = REX_LOAD_U32(dst + 116);
    uint32_t data = 0;
    const bool ok = REX_LOAD_U32(g + 112) == dst && REX_LOAD_U32(REX_LOAD_U32(dst) + 332) == 0x8255F178u &&
                    REX_LOAD_U32(dst + 40) == 32 && REX_LOAD_U32(dst + 92) >= 9 &&
                    REX_LOAD_U32(dst + 68) == REX_LOAD_U32(dst + 72) &&
                    !(list < 5 && int32_t(REX_LOAD_U32(img + 48) * REX_LOAD_U32(img + 44)) > 40000) &&
                    blit::FastData(base, dst, img, &data);
    if (!ok) { bt.Drop(); return; }
    const uint32_t tex = BoundTex(base, dev), src = REX_LOAD_U32(data + 8);
    bt.smooth = smooth;
    if (bt.img != img || bt.tex != tex || bt.src != src) {
      bt.img = img; bt.tex = tex; bt.src = src;
      for (Cel& c : bt.cel) c.state = 0;
    }
  };

  // an unrotated (or odd) sprite by the game's own calls; R: the guest source rectangle
  auto guest_draw = [&](uint32_t img, uint32_t helper, uint32_t R, float x, float y, float scale, float rot) {
    if (!cels) {
      ctx.r3.u64 = g; ctx.r4.u64 = img; ctx.r5.u64 = R;
      ctx.f1.f64 = x; ctx.f2.f64 = y; ctx.f3.f64 = rot; ctx.f4.f64 = scale; ctx.f5.f64 = scale;
      ctx.lr = 0x829E10ECu;
      sub_829500E0(ctx, base);
      return;
    }
    const uint32_t T = F + 256;
    ctx.r3.u64 = T; ctx.lr = 0x829E1168u;
    sub_8243AD30(ctx, base);
    ctx.r3.u64 = T; ctx.f1.f64 = scale; ctx.f2.f64 = scale; ctx.lr = 0x829E1188u;
    sub_8243AFE8(ctx, base);
    if (rot != 0.0f) { ctx.r3.u64 = T; ctx.f1.f64 = rot; ctx.lr = 0x829E119Cu; sub_8243AF58(ctx, base); }
    ctx.r3.u64 = helper; ctx.r4.u64 = g; ctx.r5.u64 = img; ctx.r6.u64 = T; ctx.r7.u64 = R;
    ctx.f1.f64 = x; ctx.f2.f64 = y; ctx.r10.u64 = 1; ctx.lr = 0x829E1238u;
    sub_829CB820(ctx, base);
  };

  uint32_t last = 0;
  for (uint32_t it = REX_LOAD_U32(lo); it != REX_LOAD_U32(hi); it += 4) {
    const uint32_t e = REX_LOAD_U32(it);
    if (it + 12 < REX_LOAD_U32(hi)) {
      const uint8_t* pf = reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(it + 8)));
      __builtin_prefetch(pf); __builtin_prefetch(pf + 32); __builtin_prefetch(pf + 448);
    }
    if (REX_LOAD_U8(e + 12) != layer || REX_LOAD_U8(e + 448) != 0) continue;
    float px = LF(base, e + 16), py = LF(base, e + 20);
    if (const uint32_t gem = REX_LOAD_U32(e + 40)) {
      Gem& m = gems[(gem >> 5) & 7];
      if (m.gem != gem) {
        m.gem = gem;
        ctx.r3.u64 = gem + 152; ctx.lr = 0x829E0F74u;
        sub_82420BD8(ctx, base);
        m.visible = ctx.f1.f64 > 0.0;
        if (m.visible) {
          const uint32_t b = REX_LOAD_U32(gem);
          ctx.r3.u64 = b; ctx.lr = 0x829E0F90u;
          REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(b) + 700));
          m.x = float(ctx.r3.s32) + LF(base, gem + 16);
          ctx.r3.u64 = b; ctx.lr = 0x829E0FE4u;
          REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(b) + 704));
          m.y = float(ctx.r3.s32) + LF(base, gem + 20);
        }
      }
      if (!m.visible) continue;
      px = (fshift + px) + m.x;  // the position while drawing
      py = py + m.y;
      SF(base, e + 16, px - (fshift + m.x));  // and the original's restore of it
      SF(base, e + 20, py - m.y);
    }
    last = e;
    if (bj3fxthin::Skip(list, e)) continue;

    int32_t own[4], out[4];
    color(e, own, out);
    const uint32_t img = REX_LOAD_U32(e + 400);
    const float scale = LF(base, e + 88), rot = LF(base, e + 144);
    const float k = float(int32_t(REX_LOAD_U32(app + 2160)));
    const float x = (px * k) * kPos, y = (k * py) * kPos;
    int32_t idx = 0;
    if (cels) {
      const float a = LF(base, e + 76) * 64.0f;
      idx = Trunc(a > 63.0f ? 63.0f : a);
    }

    // the game's own path: no rotation, or rotation without scale (not a plain matrix draw there), or an odd cel
    const uint32_t helper = REX_LOAD_U32(0x82FB23F4u);
    const bool flat = rot == 0.0f;
    const bool odd = idx < 0 || REX_LOAD_U8(helper + 8) != 0 || (!flat && !cels && scale == one) ||
                     (flat && (!(scale >= 0.0f) || (!cels && scale == one) || !unscaled ||
                               (REX_LOAD_U8(helper + 9) != 0 && REX_LOAD_U32(img + 32) != 0)));
    const bool want_smooth = flat ? smooth_flat : smooth_rot;
    const bool ready = bt.img == img && bt.smooth == want_smooth;
    if (odd || (flat && !ready)) {
      commit(own, out);
      if (odd) bt.Drop();
      const uint32_t R = F + 176;
      int32_t rc[4];
      cel_rect(img, idx < 0 ? 0 : idx, rc);
      if (idx < 0) {  // the game's own arithmetic for a negative cel
        const int32_t cols = int32_t(REX_LOAD_U32(img + 56));
        rc[0] = (idx - idx / cols * cols) * rc[2]; rc[1] = idx / cols * rc[3];
      }
      for (int i = 0; i < 4; ++i) REX_STORE_U32(R + 4 * i, uint32_t(rc[i]));
      guest_draw(img, helper, R, x, y, scale, rot);
      if (!odd) capture(img, want_smooth);
      continue;
    }

    // scale, then rotate: [c s; -s c] x scale
    float sn = 0, cs = 0;
    if (!flat) {
      SinCos(rot, &sn, &cs);
      sn *= scale; cs *= scale;
    }

    if (ready) {
      Cel& c = bt.cel[idx];
      if (c.state == 0) {  // the cel's rectangle and final texture coordinates
        c.state = 2;
        int32_t rc[4];
        cel_rect(img, idx, rc);
        const int32_t rx = rc[0], ry = rc[1], w = rc[2], h = rc[3];
        if (w > 0 && h > 0) {
          REX_STORE_U32(F + 96, uint32_t(w)); REX_STORE_U32(F + 100, uint32_t(h));
          blit::TileLookup(ctx, base, bt.src, img, rx, ry, F);
          if (ctx.r3.u32 == bt.tex && int32_t(REX_LOAD_U32(F + 96)) == w && int32_t(REX_LOAD_U32(F + 100)) == h) {
            const uint32_t u0 = REX_LOAD_U32(F + 120), u1 = REX_LOAD_U32(F + 112), v0 = REX_LOAD_U32(F + 116),
                           v1 = REX_LOAD_U32(F + 104);
            const uint32_t U[4] = {u0, u1, u0, u1}, V[4] = {v0, v0, v1, v1};
            const uint32_t Q = F + 384;
            for (int i = 0; i < 4; ++i) { REX_STORE_U32(Q + 32 * i + 24, U[i]); REX_STORE_U32(Q + 32 * i + 28, V[i]); }
            blit::UvApply(base, REX_LOAD_U32(dst + 116), Q);
            for (int i = 0; i < 4; ++i) std::memcpy(c.uv + 2 * i, REX_RAW_ADDR(Q + 32 * i + 24), 8);
            c.hw = float(w) * 0.5f; c.hh = float(h) * 0.5f;
            c.state = 1;
          }
        }
      }
      if (c.state == 1) {
        float X[4], Y[4];
        if (flat) {
          const float fw = c.hw * 2.0f, fh = c.hh * 2.0f;
          int32_t dx, dy, dw, dh;
          if (cels) {  // 829CB820
            const float hx = scale * c.hw, hy = scale * c.hh;
            dw = Trunc(hx * 2.0f); dh = Trunc(hy * 2.0f); dx = Trunc(x - hx); dy = Trunc(y - hy);
          } else {  // 829500E0: from the size of one cel
            dw = Trunc(float(int32_t(REX_LOAD_U32(img + 44)) / int32_t(REX_LOAD_U32(img + 56))) * scale);
            dh = Trunc(float(int32_t(REX_LOAD_U32(img + 48)) / int32_t(REX_LOAD_U32(img + 52))) * scale);
            dx = Trunc(x - float(dw / 2)); dy = Trunc(y - float(dh / 2));
          }
          if (dw <= 0 || dh <= 0) continue;
          const float l = float(gix + dx), t = float(giy + dy);
          const float r = (float(dw) / fw) * fw + l, b = (float(dh) / fh) * fh + t;
          X[0] = X[2] = l + doff; X[1] = X[3] = r + doff; Y[0] = Y[1] = t + doff; Y[2] = Y[3] = b + doff;
        } else {
          const float A = cs * c.hw, B = sn * c.hh, C = -sn * c.hw, D = cs * c.hh;
          const float ox = x + gx, oy = y + gy;
          X[0] = ox - A - B; X[1] = ox + A - B; X[2] = ox - A + B; X[3] = ox + A + B;
          Y[0] = oy - C - D; Y[1] = oy + C - D; Y[2] = oy - C + D; Y[3] = oy + C + D;
        }
        bool inside = true;
        if (!clip_all)
          for (int i = 0; i < 4; ++i)
            if (X[i] < cl || X[i] >= cr || Y[i] < ct || Y[i] >= cb) { inside = false; break; }
        if (inside) {
          if (REX_LOAD_U32(dst + 92) - REX_LOAD_U32(dst + 88) < 6) {
            ctx.r3.u64 = dst; ctx.lr = 0x8256573Cu;
            REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
          }
          const uint32_t n = REX_LOAD_U32(dst + 88);
          const float z = LF(base, REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(dst + 116) + 488) + 144) + 32);
          const uint32_t col = (uint32_t(out[3]) << 24) | ((uint32_t(out[0]) & 0xFF) << 16) |
                               ((uint32_t(out[1]) & 0xFF) << 8) | (uint32_t(out[2]) & 0xFF);
          PutQuad(reinterpret_cast<uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(dst + 84) + 32 * n)), X, Y, z, one, col, c.uv);
          REX_STORE_U32(dst + 88, n + 6);
          if (n + 6 + 3 > REX_LOAD_U32(dst + 92)) {
            ctx.r3.u64 = dst; ctx.lr = 0x82565908u;
            REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
          }
          continue;
        }
      }
    }

    // the game's own draw: sets the device state for this image, or clips this sprite
    {
      const uint32_t M = F + 128, R = F + 176;
      int32_t rc[4];
      cel_rect(img, idx, rc);
      for (int i = 0; i < 4; ++i) REX_STORE_U32(R + 4 * i, uint32_t(rc[i]));
      commit(own, out);
      if (flat) {  // clipped: the same calls as above
        guest_draw(img, helper, R, x, y, scale, rot);
      } else {
        const float m[9] = {cs, sn, 0.0f, -sn, cs, 0.0f, 0.0f, 0.0f, one};
        for (int i = 0; i < 9; ++i) SF(base, M + 4 * i, m[i]);
        ctx.r3.u64 = g; ctx.r4.u64 = img; ctx.r5.u64 = M; ctx.r6.u64 = R; ctx.f1.f64 = x; ctx.f2.f64 = y;
        ctx.lr = 0x829CB878u;
        sub_8240C508(ctx, base);
      }
      capture(img, want_smooth);
    }
  }
  if (last) { int32_t own[4], out[4]; color(last, own, out); commit(own, out); }
  REX_STORE_U32(g + 100, 0);
  ctx.r1.u32 = sp0;
  ctx.lr = lr0;
  return true;
}
}  // namespace bejeweled3::fxl
