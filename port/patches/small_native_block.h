// bejeweled3-vita (apply_vita_small_native.py, 2026-12-19): four general functions in native code.
//   Triangles  sub_82566510  a list of triangles into the device's batch (DrawTrianglesTex: particles, lightning, ribbons, sparkles)
//   CurveCopy  sub_825411F0  curve = curve: in place when both have as many points (the game frees and allocates four arrays)
//   ClipFan    sub_825650A0  a picture or triangle cut at the clip rectangle's edges (two lists of 100 corners made and cleared per call)
//   Format     sub_824231D0  string = format("...%d...", numbers): without the C library
// Off: ux0:data/bejeweled3/nosmall.txt.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(sub_8255F470);  // device: send the batch
REX_EXTERN(sub_82532658);  // render states: texture r5 for stage r4
REX_EXTERN(sub_825325F8);  // render states: depth of flat pictures
REX_EXTERN(sub_822C0EA8);  // string = r4, r5 characters

namespace bejeweled3::small {
inline bool On() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nosmall.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
inline float F(uint8_t* base, uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline uint32_t Be(float f) { uint32_t v; std::memcpy(&v, &f, 4); return __builtin_bswap32(v); }

// n corners (big-endian, 32 bytes: x y z w colour - u v) cut at the rectangle clip (x y w h), then drawn as a fan into the device's batch
inline void ClipFan(PPCContext& ctx, uint8_t* base, uint32_t dev, uint32_t clip, const uint32_t (*corners)[8], uint32_t n) {
  struct V { float x, y, u, v; uint32_t z, w, colour, extra; };
  static constexpr uint32_t kMost = 24;
  V a[kMost], b[kMost];
  auto f = [](uint32_t be) { const uint32_t v = __builtin_bswap32(be); float r; std::memcpy(&r, &v, 4); return r; };
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t* c = corners[i];
    a[i] = {f(c[0]), f(c[1]), f(c[6]), f(c[7]), c[2], c[3], __builtin_bswap32(c[4]), c[5]};
  }
  const int32_t cx = int32_t(REX_LOAD_U32(clip)), cy = int32_t(REX_LOAD_U32(clip + 4)), cw = int32_t(REX_LOAD_U32(clip + 8)), ch = int32_t(REX_LOAD_U32(clip + 12));
  const float limit[4] = {float(cx), float(cy), float(cx + cw), float(cy + ch)};
  V *from = a, *to = b;
  for (int side = 0; side < 4 && n >= 2; ++side) {
    const bool tall = side & 1, far = side > 1;
    const float l = limit[side];
    uint32_t m = 0;
    const V* p = &from[n - 1];
    float pd = tall ? p->y : p->x;
    for (uint32_t i = 0; i < n; ++i) {
      const V* q = &from[i];
      const float qd = tall ? q->y : q->x;
      const bool pout = far ? pd >= l : pd < l, qout = far ? qd >= l : qd < l;
      if (pout != qout) {
        const float t = (l - pd) / (qd - pd);
        V& o = to[m++];
        o = *p;
        o.x += (q->x - p->x) * t, o.y += (q->y - p->y) * t, o.u += (q->u - p->u) * t, o.v += (q->v - p->v) * t;
        if (p->colour != q->colour) {
          uint32_t c = 0;
          for (int k = 0; k < 32; k += 8) {
            const float c0 = float((p->colour >> k) & 255), c1 = float((q->colour >> k) & 255);
            c |= (uint32_t(int32_t(c0 + (c1 - c0) * t)) & 255) << k;
          }
          o.colour = c;
        }
      }
      if (!qout) to[m++] = *q;
      p = q, pd = qd;
    }
    n = m;
    V* other = from;
    from = to, to = other;
  }
  if (n < 3) return;
  const uint32_t table = REX_LOAD_U32(dev);
  auto flush = [&] {
    const uint64_t r3 = ctx.r3.u64, lr = ctx.lr;
    ctx.r3.u64 = dev, ctx.lr = 0x82563BC8u;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(table + 336));
    ctx.r3.u64 = r3, ctx.lr = lr;
  };
  const uint32_t room = REX_LOAD_U32(dev + 92), need = 3 * (n - 2);
  if (need > room - REX_LOAD_U32(dev + 88)) flush();
  uint32_t at = REX_LOAD_U32(dev + 88);
  uint32_t out[kMost][8];
  for (uint32_t i = 0; i < n; ++i) {
    const V& v = from[i];
    out[i][0] = Be(v.x), out[i][1] = Be(v.y), out[i][2] = v.z, out[i][3] = v.w, out[i][4] = __builtin_bswap32(v.colour), out[i][5] = v.extra, out[i][6] = Be(v.u), out[i][7] = Be(v.v);
  }
  uint8_t* put = REX_RAW_ADDR(REX_LOAD_U32(dev + 84) + at * 32);
  for (uint32_t i = 2; i < n; ++i, put += 96) {
    std::memcpy(put, out[0], 32);
    std::memcpy(put + 32, out[i - 1], 64);
  }
  at += need;
  REX_STORE_U32(dev + 88, at);
  if (at + 3 > room) flush();
}

// device r3, rectangle r4, list of corners r5 (+3200 -> corners, +3204 count)
inline bool Clip(PPCContext& ctx, uint8_t* base) {
  const uint32_t dev = ctx.r3.u32, n = REX_LOAD_U32(ctx.r5.u32 + 3204);
  if (!On() || n > 8 || REX_LOAD_U32(dev + 40) != 32 || REX_LOAD_U32(dev + 92) < 64) return false;
  uint32_t c[8][8];
  std::memcpy(c, REX_RAW_ADDR(REX_LOAD_U32(ctx.r5.u32 + 3200)), 32 * n);
  ClipFan(ctx, base, dev, ctx.r4.u32, c, n);
  return true;
}

// texture r3 (+4 -> surface, +256/+260 scale of the coordinates), device r4, vertices r6 (32 bytes: x y z w colour - u v), r7 triangles, r8 colour for
// vertices without one, f1/f2 added to the place, clip rectangle at 84(sp)
inline bool Triangles(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t tex = ctx.r3.u32, dev = ctx.r4.u32, list = ctx.r6.u32, n = ctx.r7.u32, plain = ctx.r8.u32, clip = REX_LOAD_U32(ctx.r1.u32 + 84);
  const uint32_t table = REX_LOAD_U32(dev);
  if (int32_t(n) <= 0 || REX_LOAD_U32(table + 332) != 0x8255F178u || REX_LOAD_U32(dev + 40) != 32 || REX_LOAD_U32(dev + 92) < 6) return false;
  const float us = F(base, tex + 256), vs = F(base, tex + 260);
  if (us > 1.0f || vs > 1.0f) return false;
  const PPCContext saved = ctx;
  const float tx = float(saved.f1.f64), ty = float(saved.f2.f64);
  const uint32_t frame = saved.r1.u32 - 256, states = REX_LOAD_U32(dev + 116), surface = REX_LOAD_U32(REX_LOAD_U32(tex + 4));
  REX_STORE_U32(frame, saved.r1.u32);
  ctx.r1.u64 = frame;
  auto flush = [&] { ctx.r3.u64 = dev; ctx.lr = 0x82566688u; REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(table + 336)); };
  const uint32_t d = REX_LOAD_U32(states + 488);
  if (REX_LOAD_U32(REX_LOAD_U32(d + 176) + 32) != surface) {
    ctx.r3.u64 = dev, ctx.lr = 0x82566588u;
    sub_8255F470(ctx, base);
    ctx.r3.u64 = states, ctx.r4.u64 = 0, ctx.r5.u64 = surface, ctx.lr = 0x8256659Cu;
    sub_82532658(ctx, base);
  }
  ctx.r3.u64 = states, ctx.lr = 0x825665A4u;
  sub_825325F8(ctx, base);
  const uint32_t z = Be(float(ctx.f1.f64)), one = Be(1.0f);
  const bool turned = REX_LOAD_U32(dev + 68) != REX_LOAD_U32(dev + 72);
  float m[6] = {1, 0, 0, 0, 1, 0};
  if (turned) for (int i = 0; i < 6; ++i) m[i] = F(base, REX_LOAD_U32(dev + 72) - 36 + 4 * i);
  float l = 0, t = 0, r = 0, b = 0;
  bool cut = false;
  if (clip) {
    const int32_t cx = int32_t(REX_LOAD_U32(clip)), cy = int32_t(REX_LOAD_U32(clip + 4)), cw = int32_t(REX_LOAD_U32(clip + 8)), ch = int32_t(REX_LOAD_U32(clip + 12));
    cut = cx || cy || cw != int32_t(REX_LOAD_U32(dev + 56)) || ch != int32_t(REX_LOAD_U32(dev + 60));
    l = float(cx), t = float(cy), r = float(cx + cw), b = float(cy + ch);
  }
  // the texture coordinates' transform of the picture's piece (sub_825328B8)
  const uint32_t ua = REX_LOAD_U32(d + 224), ub = REX_LOAD_U32(d + 240);
  const bool piece = F(base, ua + 32) >= 0.5f;
  const float ox = F(base, ua + 40), oy = F(base, ua + 44), s0 = F(base, ub + 32), s1 = F(base, ub + 36), t0 = F(base, ub + 40), t1 = F(base, ub + 44);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t from = list + i * 96;
    uint32_t v[3][8];
    bool inside = true;
    for (int k = 0; k < 3; ++k) {
      const uint32_t p = from + 32 * k;
      float x = F(base, p) + tx, y = F(base, p + 4) + ty;
      if (turned) {
        x = m[0] * x + m[1] * y + m[2];
        y = m[4] * y + m[3] * x + m[5];  // the game really takes the new x here
      }
      if (cut && (x < l || x >= r || y < t || y >= b)) inside = false;
      float u = F(base, p + 24) * us, w = F(base, p + 28) * vs;
      if (piece) {
        const float u0 = u;
        u = u0 * s0 + ox + w * t0;
        w = s1 * u0 + oy + t1 * w;
      }
      const uint32_t own = REX_LOAD_U32(p + 16);
      v[k][0] = Be(x), v[k][1] = Be(y), v[k][2] = z, v[k][3] = one, v[k][4] = __builtin_bswap32(own ? own : plain), v[k][5] = 0, v[k][6] = Be(u), v[k][7] = Be(w);
    }
    if (!inside) {  // cut at the rectangle's edge
      ClipFan(ctx, base, dev, clip, v, 3);
      continue;
    }
    if (REX_LOAD_U32(dev + 88) > REX_LOAD_U32(dev + 92) - 3) flush();
    const uint32_t at = REX_LOAD_U32(dev + 88);
    std::memcpy(REX_RAW_ADDR(REX_LOAD_U32(dev + 84) + at * 32), v, 96);
    REX_STORE_U32(dev + 88, at + 3);
  }
  ctx = saved;
  return true;
}

// curve: +0 n places, +4 n-1 steps, +8 a number, +12 n, +16 2n-2 pairs, +20 n pairs
inline bool CurveCopy(PPCContext& ctx, uint8_t* base) {
  const uint32_t to = ctx.r3.u32, from = ctx.r4.u32, n = REX_LOAD_U32(from + 12);
  if (!On() || to == from || n < 2 || n > 4096 || REX_LOAD_U32(to + 12) != n) return false;
  static constexpr uint32_t kAt[4] = {0, 4, 16, 20};
  const uint32_t bytes[4] = {4 * n, 4 * (n - 1), 8 * (2 * n - 2), 8 * n};
  for (uint32_t a : kAt) if (!REX_LOAD_U32(to + a) || !REX_LOAD_U32(from + a)) return false;
  for (int i = 0; i < 4; ++i) std::memmove(REX_RAW_ADDR(REX_LOAD_U32(to + kAt[i])), REX_RAW_ADDR(REX_LOAD_U32(from + kAt[i])), bytes[i]);
  REX_STORE_U32(to + 8, REX_LOAD_U32(from + 8));
  return true;
}

// string r3 (not yet made: 16 characters or their address, +16 length, +20 room), format r4, numbers r5...
inline bool Format(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t out = ctx.r3.u32;
  const char* f = reinterpret_cast<const char*>(REX_RAW_ADDR(ctx.r4.u32));
  const uint32_t number[6] = {ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32, ctx.r9.u32, ctx.r10.u32};
  char text[128];
  uint32_t n = 0, used = 0;
  for (; *f; ++f) {
    if (n > 100) return false;
    if (*f != '%') { text[n++] = *f; continue; }
    if (*++f != 'd' || used == 6) return false;
    const int32_t v = int32_t(number[used++]);
    uint32_t left = v < 0 ? 0u - uint32_t(v) : uint32_t(v);
    char digits[12];
    int k = 0;
    do { const uint32_t q = left / 10; digits[k++] = char('0' + (left - q * 10)); left = q; } while (left);
    if (v < 0) text[n++] = '-';
    while (k) text[n++] = digits[--k];
  }
  text[n] = 0;
  REX_STORE_U32(out + 20, 15);
  REX_STORE_U32(out + 16, n < 16 ? n : 0);
  if (n < 16) {
    std::memcpy(REX_RAW_ADDR(out), text, n + 1);
    return true;
  }
  REX_STORE_U8(out, 0);
  const uint64_t sp = ctx.r1.u64, lr = ctx.lr;
  const uint32_t frame = ctx.r1.u32 - 384;
  REX_STORE_U32(frame, ctx.r1.u32);
  std::memcpy(REX_RAW_ADDR(frame + 128), text, n + 1);
  ctx.r1.u64 = frame, ctx.r4.u64 = frame + 128, ctx.r5.u64 = n;
  ctx.lr = 0x822C0BD4u;
  sub_822C0EA8(ctx, base);
  ctx.r1.u64 = sp, ctx.lr = lr, ctx.r3.u64 = out;
  return true;
}
}  // namespace bejeweled3::small
