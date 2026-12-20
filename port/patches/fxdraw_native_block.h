// bejeweled3-vita (apply_vita_fxdraw_native.py, 2026-12-18): drawing the particles of one emitter, sub_82454FF0 with the
// particle transform sub_82454730 (effect r3, graphics r4, layer r5, emitter r6, particle list r7, pass r8).
// Values that depend only on the emitter and the effect's frame are worked out once per call instead of once per particle.
// The game's own functions still set the colour (sub_8240BB58), draw the sprite (Bj3FxSprite, with the size guard and the
// grouping by image) and evaluate point curves. Visual only.
// Off: ux0:data/bejeweled3/nofxd.txt. Check: fxdcheck.txt works everything out first, puts the particles back, runs the
// recompiled code and compares what it draws and stores.
// 2026-12-19, Direct below: sprites with the image, blend mode and filter of the one before are written straight into the
// image's vertex batch. Off: nofxp.txt. Check: fxpcheck.txt lets the game draw them and compares the vertices.
// 2026-12-19, later: also under the target's transform stack (+68/+72: the effects of the board, two thirds of all sprites when a power
// gem goes off; sub_825661E0 multiplies the corners with its top and always smooths), sprites wholly outside the clip are left out,
// and the ones across its edge are cut here (sub_825650A0). Off (the cutting): nofxclip.txt.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "bj3_blit_native.h"

REX_EXTERN(sub_82453938);
REX_EXTERN(sub_824516A0);
REX_EXTERN(sub_82451BF0);
REX_EXTERN(sub_8240BB58);
bool Bj3FxSizeOk(uint8_t* base, uint32_t xform, uint32_t rect, uint32_t effect, uint32_t particle);
void Bj3FxSprite(PPCContext& ctx, uint8_t* base);
extern bool g_bj3_fx_measuring;
extern void (*g_bj3_fx_capture)(const uint32_t* rect, uint32_t image, uint32_t mode, const int32_t* colour, const float* m);  // fx_share_block.cpp: look at the sprites, draw none
void Bj3FxDrawReport(uint64_t sprites, uint64_t bad, const char* what, float want, float got);

namespace bejeweled3::fxdraw {
inline bool Exists(const char* path) {
  if (std::FILE* f = std::fopen(path, "rb")) { std::fclose(f); return true; }
  return false;
}
inline bool On() {
  static const bool on = !Exists("ux0:data/bejeweled3/nofxd.txt");
  return on;
}
inline bool CheckOn() {
  static const bool on = Exists("ux0:data/bejeweled3/fxdcheck.txt");
  return on;
}
inline float F(uint8_t* base, uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline void SetF(uint8_t* base, uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); REX_STORE_U32(a, v); }
inline int32_t I(uint8_t* base, uint32_t a) { return int32_t(REX_LOAD_U32(a)); }

constexpr float kRad = 0.01745329238474369f;
constexpr uint32_t kWholeGroup = 12;  // particles in an emitter that are never thinned
struct Point { float x, y; };
inline bool s_dry = false;  // check mode: the curves' stored values stay as they are, so the recompiled code works them out
struct Matrix { float m[9]; };
constexpr Matrix kIdentity{{1, 0, 0, 0, 1, 0, 0, 0, 1}};
inline Matrix Mul(const Matrix& a, const Matrix& b) {
  Matrix r;
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j) r.m[3 * i + j] = a.m[3 * i] * b.m[j] + a.m[3 * i + 1] * b.m[3 + j] + a.m[3 * i + 2] * b.m[6 + j];
  return r;
}
struct Angle { float s, c; };
inline Angle SinCos(float angle) { return {std::sin(angle), std::cos(angle)}; }
inline void Rotate(Matrix& a, Angle t) {  // sub_822E00F0: the turn is applied after a
  const float s = t.s, c = t.c;
  for (int j = 0; j < 3; ++j) {
    const float p = a.m[j], q = a.m[3 + j];
    a.m[j] = c * p + s * q;
    a.m[3 + j] = c * q - s * p;
  }
}
inline void Rotate(Matrix& a, float angle) { Rotate(a, SinCos(angle)); }
inline Point Apply(const Matrix& a, Point p) { return {a.m[0] * p.x + a.m[1] * p.y + a.m[2], a.m[3] * p.x + a.m[4] * p.y + a.m[5]}; }

// A newborn particle's life is 0 / 0 for one frame: the comparisons below are written so that "not a number" goes the way
// the game's branches take it (first segment, first key).
// A curve's value at t (sub_82453938): +0 table, +16 / +20 keys {time, value}, +44 kind, +60 / +64 last time and value.
inline float Curve(PPCContext& ctx, uint8_t* base, uint32_t c, float t, float empty) {
  if (F(base, c + 60) == t) return F(base, c + 64);
  const uint32_t keys = REX_LOAD_U32(c + 16), end = REX_LOAD_U32(c + 20);
  const int32_t n = int32_t(end - keys) >> 3;
  float v;
  if (n == 1) {
    v = F(base, keys + 4);
  } else if (I(base, c + 44) <= 0) {
    v = empty;
    for (int32_t i = 1; i < n; ++i) {
      const float a = F(base, keys + 8 * i - 8), b = F(base, keys + 8 * i);
      if ((t < a || t > b) && i != n - 1) continue;
      const float r = (t - a) / (b - a), va = F(base, keys + 8 * i - 4);
      v = (F(base, keys + 8 * i + 4) - va) * (r > 1.0f ? 1.0f : r) + va;
      break;
    }
  } else {
    const uint32_t table = REX_LOAD_U32(c);
    const float first = n > 0 ? F(base, keys) : 0.0f, last = n > 0 ? F(base, end - 8) : 2.0f;
    if (last > 1.0010000467300415f || REX_LOAD_U32(c + 4) - table < 4) {  // solved step by step, or no table yet
      const uint64_t lr = ctx.lr;
      ctx.r3.u64 = c;
      ctx.f1.f64 = t;
      ctx.f2.f64 = empty;
      ctx.lr = 0x824553B0u;
      sub_82453938(ctx, base);
      ctx.lr = lr;
      return float(ctx.f1.f64);
    }
    const float x = (t - first) / (last - first) * 255.0f + 0.5f;
    if (!(x > 0.0f)) v = F(base, keys + 4);
    else if (!(x < 255.0f)) v = F(base, end - 4);
    else {
      const int32_t i = int32_t(x);
      const float r = x - float(i);
      v = F(base, table + 4 * i + 4) * r + (1.0f - r) * F(base, table + 4 * i);
    }
  }
  if (!s_dry) {
    SetF(base, c + 60, t);
    SetF(base, c + 64, v);
  }
  return v;
}

inline uint32_t Blend(uint32_t a, uint32_t b, float t) {  // sub_82450F68
  const float x = t * 255.0f;
  const int32_t w = x >= 255.0f ? 255 : x > 0.0f ? int32_t(x) : 0, u = 255 - w;
  uint32_t r = 0;
  for (int s = 0; s < 32; s += 8) r |= (((((a >> s) & 255) * u + ((b >> s) & 255) * w) >> 8) & 255) << s;
  return r;
}
inline uint32_t Gradient(uint8_t* base, uint32_t list, float t) {  // sub_82453410: keys {colour, place}
  const uint32_t keys = REX_LOAD_U32(list), end = REX_LOAD_U32(list + 4);
  const int32_t n = int32_t(end - keys) >> 3;
  if (n == 1) return REX_LOAD_U32(keys);
  if (n < 1) return 0;
  const float first = F(base, keys + 4);
  // One rounding, as the game's fmadds: the keys can hold a step, and a particle exactly on it must fall on the same side.
  const float x = float(double(F(base, end - 4) - first) * double(t) + double(first));
  for (int32_t i = 1; i < n; ++i) {
    const float a = F(base, keys + 8 * i - 4), b = F(base, keys + 8 * i + 4);
    if ((x < a || x > b) && i != n - 1) continue;
    const float r = (x - a) / (b - a);
    return Blend(REX_LOAD_U32(keys + 8 * i - 8), REX_LOAD_U32(keys + 8 * i), r > 1.0f ? 1.0f : r);
  }
  return 0;
}
inline float Repeat(uint8_t* base, uint32_t count, float life) {  // the gradient runs count + 1 times over the life
  const int32_t k = I(base, count) + 1;
  if (k == 1) return life;
  const float x = float(k) * life;
  return x - float(int32_t(x));
}

template <class T> struct Once {
  T v{};
  bool have = false;
  template <class Make> const T& operator()(Make&& make) {
    if (!have) { v = make(); have = true; }
    return v;
  }
};

struct Sprite {  // what one particle draws
  uint32_t particle, image, mode, rect[4];
  int32_t colour[4];
  float opacity;  // before the game keeps its lowest byte only (256 becomes 0)
  Matrix m;
};

// Sprites written into the destination image's own vertex batch, behind one that the game drew (it sets the device state).
// The state is still good for the next emitter when that batch ends with our last vertex: the game empties it before
// every change of state. Main thread only.
struct Direct {
  struct Uv { uint32_t rect[4]; bool good; uint32_t uv[8]; };
  uint32_t img = 0;  // 0: no state known
  uint32_t g = 0, dst = 0, mode = 0, tex = 0, src = 0, buf = 0, n = 0, smooth = 0;  // smooth: the filter in use
  uint8_t tail[32];
  Uv uv[16];
  uint32_t uvs = 0;
  // read once per emitter
  bool on = false, open = false, pushed = false, pending = false, stacked = false, outside = false, large = false;
  float top_m[6], shift = 0.0f;  // the top of the transform stack; the target's own offset (+4), which the game adds only when the origin is not 0
  float gx = 0, gy = 0, left = 0, right = 0, top = 0, bottom = 0;
  int32_t tint[4], own[4], out[4];
  uint8_t quad[18 * 32];  // a cut sprite has up to 8 corners, so 6 triangles
  uint32_t verts = 6;
  bool verts_cut = false;
  uint64_t checked = 0, bad = 0, game = 0;

  static bool Enabled() { static const bool on = !Exists("ux0:data/bejeweled3/nofxp.txt"); return on; }
  static bool Check() { static const bool on = Exists("ux0:data/bejeweled3/fxpcheck.txt"); return on; }

  bool StateFits(uint8_t* base, uint32_t image, uint32_t* source) {
    uint32_t data = 0;
    if (REX_LOAD_U32(g + 112) != dst || REX_LOAD_U32(REX_LOAD_U32(dst) + 332) != 0x8255F178u || REX_LOAD_U32(dst + 40) != 32 ||
        REX_LOAD_U32(dst + 92) < 9 || !REX_LOAD_U8(g + 104) ||
        !blit::FastData(base, dst, image, &data))
      return false;
    *source = REX_LOAD_U32(data + 8);
    return true;
  }
  uint32_t Filter(uint8_t* base, uint32_t graphics) const { return stacked ? 1u : REX_LOAD_U8(graphics + 107); }
  void Begin(uint8_t* base, uint32_t graphics) {
    on = Enabled() && blit::NativeOn() && !blit::g_capture && !g_bj3_fx_measuring;
    pending = false;
    if (!on) { img = 0; return; }
    const uint32_t image = REX_LOAD_U32(graphics + 112);
    stacked = REX_LOAD_U32(image + 68) != REX_LOAD_U32(image + 72);
    if (stacked) {
      static const bool stack_on = !Exists("ux0:data/bejeweled3/nofxstack.txt");  // off: as before 2026-12-19
      if (!stack_on) { on = false; img = 0; return; }
      shift = F(base, graphics + 8) == 0.0f && F(base, graphics + 12) == 0.0f ? 0.0f : F(base, image + 4);
      const uint32_t t = REX_LOAD_U32(image + 72) - 36;
      for (int i = 0; i < 6; ++i) top_m[i] = F(base, t + 4 * i);
      if (F(base, t + 24) != 0.0f || F(base, t + 28) != 0.0f || F(base, t + 32) != 1.0f) { on = false; img = 0; return; }
    }
    if (img) {
      uint32_t source = 0;
      const bool same = g == graphics && dst == image && n >= 6 && REX_LOAD_U32(dst + 88) == n && REX_LOAD_U32(dst + 84) == buf &&
                        std::memcmp(REX_RAW_ADDR(buf + 32 * (n - 1)), tail, 32) == 0 && Filter(base, graphics) == smooth &&
                        StateFits(base, img, &source) && source == src && blit::BoundTex(base, REX_LOAD_U32(dst + 116)) == tex;
      if (!same) img = 0;
    }
    g = graphics;
    dst = image;
    gx = F(base, g + 8);
    gy = F(base, g + 12);
    const int32_t x = I(base, g + 32), y = I(base, g + 36), w = I(base, g + 40), h = I(base, g + 44);
    open = x == 0 && y == 0 && w == I(base, dst + 56) && h == I(base, dst + 60);  // the whole picture: never clipped
    left = float(x); right = float(x + w); top = float(y); bottom = float(y + h);
    const uint32_t stack = REX_LOAD_U32(g + 48), end = REX_LOAD_U32(g + 52);
    pushed = int32_t(end - stack) >> 4 != 0;
    if (pushed) for (int i = 0; i < 4; ++i) tint[i] = I(base, end - 16 + 4 * i);
  }
  // After a sprite drawn by the game; before: the batch's length ahead of it. An unchanged length can be a sprite put off
  // by the grouping: nothing is known then.
  void Learn(uint8_t* base, uint32_t image, uint32_t blend, uint32_t before) {
    pending = false;
    const uint32_t was = img;
    img = 0;
    const uint32_t count = REX_LOAD_U32(dst + 88);
    uint32_t source = 0;
    if (!on || count == before || count < 6 || !StateFits(base, image, &source)) return;
    const uint32_t bound = blit::BoundTex(base, REX_LOAD_U32(dst + 116));
    if (was != image || tex != bound || src != source) uvs = 0;
    img = image; tex = bound; src = source; mode = blend;
    large = int32_t(REX_LOAD_U32(image + 48) * REX_LOAD_U32(image + 44)) > 40000;
    smooth = Filter(base, g);
  }
  // Texture coordinates of a part of the image; null when it spans more than one texture. frame: +84..+127 and +128..+255 used.
  const uint32_t* Coordinates(PPCContext& ctx, uint8_t* base, const uint32_t* rect, uint32_t frame) {
    for (uint32_t i = 0; i < uvs; ++i)
      if (std::memcmp(uv[i].rect, rect, 16) == 0) return uv[i].good ? uv[i].uv : nullptr;
    if (uvs == 16) uvs = 0;
    Uv& u = uv[uvs++];
    std::memcpy(u.rect, rect, 16);
    u.good = false;
    if (int32_t(rect[2]) <= 0 || int32_t(rect[3]) <= 0) return nullptr;
    REX_STORE_U32(frame + 96, rect[2]);
    REX_STORE_U32(frame + 100, rect[3]);
    blit::TileLookup(ctx, base, src, img, int32_t(rect[0]), int32_t(rect[1]), frame);
    if (ctx.r3.u32 != tex || REX_LOAD_U32(frame + 96) != rect[2] || REX_LOAD_U32(frame + 100) != rect[3]) return nullptr;
    const uint32_t u0 = REX_LOAD_U32(frame + 120), u1 = REX_LOAD_U32(frame + 112), v0 = REX_LOAD_U32(frame + 116), v1 = REX_LOAD_U32(frame + 104);
    const uint32_t us[4] = {u0, u1, u0, u1}, vs[4] = {v0, v0, v1, v1};
    const uint32_t q = frame + 128;
    for (int i = 0; i < 4; ++i) { REX_STORE_U32(q + 32 * i + 24, us[i]); REX_STORE_U32(q + 32 * i + 28, vs[i]); }
    blit::UvApply(base, REX_LOAD_U32(dst + 116), q);
    for (int i = 0; i < 4; ++i) std::memcpy(u.uv + 2 * i, REX_RAW_ADDR(q + 32 * i + 24), 8);
    u.good = true;
    return u.uv;
  }
  static bool CutOn() { static const bool on = !Exists("ux0:data/bejeweled3/nofxclip.txt"); return on; }
  struct Corner { float x, y, u, v; };
  // One edge of the clip; the corners start with the end of the edge from the last to the first, as in the game.
  static uint32_t CutEdge(const Corner* in, uint32_t n, Corner* to, bool vertical, bool upper, float at) {
    uint32_t m = 0;
    if (n < 2) return 0;
    for (uint32_t i = 0; i < n; ++i) {
      const Corner &p = in[i ? i - 1 : n - 1], &q = in[i];
      const float a = vertical ? p.y : p.x, b = vertical ? q.y : q.x;
      const bool pin = upper ? a < at : a >= at, qin = upper ? b < at : b >= at;
      if (pin != qin) {
        const float t = (at - a) / (b - a);
        to[m++] = {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.u + (q.u - p.u) * t, p.v + (q.v - p.v) * t};
      }
      if (qin) to[m++] = q;
    }
    return m;
  }
  bool Cut(const float* X, const float* Y, float z, uint32_t colour, const uint32_t* t) {
    auto real = [](uint32_t be) { const uint32_t v = __builtin_bswap32(be); float f; std::memcpy(&f, &v, 4); return f; };
    auto word = [](float f) { uint32_t v; std::memcpy(&v, &f, 4); return __builtin_bswap32(v); };
    Corner a[12], b[12];
    static constexpr int kOrder[4] = {0, 1, 3, 2};
    for (int i = 0; i < 4; ++i) { const int k = kOrder[i]; a[i] = {X[k], Y[k], real(t[2 * k]), real(t[2 * k + 1])}; }
    uint32_t n = CutEdge(a, 4, b, false, false, left);
    n = CutEdge(b, n, a, true, false, top);
    n = CutEdge(a, n, b, false, true, right);
    n = CutEdge(b, n, a, true, true, bottom);
    if (n < 3) { outside = true; return true; }
    if (n > 8) return false;
    const uint32_t head[2] = {word(z), word(1.0f)}, tint[2] = {__builtin_bswap32(colour), 0};
    uint8_t* to = quad;
    auto put = [&](const Corner& c) {
      const uint32_t xy[2] = {word(c.x), word(c.y)}, uv2[2] = {word(c.u), word(c.v)};
      std::memcpy(to, xy, 8); std::memcpy(to + 8, head, 8); std::memcpy(to + 16, tint, 8); std::memcpy(to + 24, uv2, 8);
      to += 32;
    };
    for (uint32_t i = 2; i < n; ++i) { put(a[0]); put(a[i - 1]); put(a[i]); }
    verts = 3 * (n - 2);
    return true;
  }
  // False: the game must draw this one (other state, or large enough for the size guard).
  bool Make(PPCContext& ctx, uint8_t* base, const Sprite& s, uint32_t frame) {
    if (!on || img != s.image || mode != s.mode) return false;
    const float w = float(int32_t(s.rect[2])), h = float(int32_t(s.rect[3]));
    const float* m = s.m.m;
    constexpr float kSmall = 256.0f * 256.0f;  // far below the guard's limit
    if (!((m[0] * m[0] + m[3] * m[3]) * w * w <= kSmall && (m[1] * m[1] + m[4] * m[4]) * h * h <= kSmall)) return false;
    const float ax = m[0] * w * 0.5f, bx = m[1] * h * 0.5f, ay = m[3] * w * 0.5f, by = m[4] * h * 0.5f;
    const float x = m[2] + gx, y = m[5] + gy;
    float X[4] = {x - ax - bx, x + ax - bx, x - ax + bx, x + ax + bx};
    float Y[4] = {y - ay - by, y + ay - by, y - ay + by, y + ay + by};
    if (stacked)
      for (int i = 0; i < 4; ++i) {
        const float px = X[i], py = Y[i];
        X[i] = top_m[0] * px + top_m[1] * py + top_m[2] + shift;
        Y[i] = top_m[3] * px + top_m[4] * py + top_m[5] + shift;
      }
    outside = !open && ((X[0] < left && X[1] < left && X[2] < left && X[3] < left) || (X[0] >= right && X[1] >= right && X[2] >= right && X[3] >= right) ||
                        (Y[0] < top && Y[1] < top && Y[2] < top && Y[3] < top) || (Y[0] >= bottom && Y[1] >= bottom && Y[2] >= bottom && Y[3] >= bottom));
    bool cut = false;
    for (int i = 0; i < 4 && !outside; ++i) {
      if (!(std::fabs(X[i]) < 1e6f && std::fabs(Y[i]) < 1e6f)) return false;
      cut = cut || (!open && (X[i] < left || X[i] >= right || Y[i] < top || Y[i] >= bottom));
    }
    if (cut && !CutOn()) return false;
    const uint32_t* const t = outside ? nullptr : Coordinates(ctx, base, s.rect, frame);
    if (!t && !outside) return false;
    for (int i = 0; i < 4; ++i) {  // sub_8240BB58: times the pushed colour
      own[i] = s.colour[i];
      const int32_t v = pushed ? int32_t(uint32_t(own[i]) * uint32_t(tint[i])) / 255 : own[i];
      out[i] = pushed && v > 255 ? 255 : v;
    }
    if (outside) return true;
    if (large && mode == 0 && out[3] >= 255) return false;  // the game draws these in a state of their own (sub_825661E0, slot 192)
    const uint32_t colour = uint32_t(out[3]) << 24 | (uint32_t(out[0]) & 255) << 16 | (uint32_t(out[1]) & 255) << 8 | (uint32_t(out[2]) & 255);
    const float z = F(base, REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(dst + 116) + 488) + 144) + 32);
    verts_cut = cut;
    if (cut) return Cut(X, Y, z, colour, t);
    verts = 6;
    blit::PutQuad(quad, X, Y, z, 1.0f, colour, t);
    return true;
  }
  void Flush(PPCContext& ctx, uint8_t* base) {
    ctx.r3.u64 = dst;
    ctx.lr = 0x8256573Cu;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
  }
  void Append(PPCContext& ctx, uint8_t* base) {
    if (outside) { pending = true; return; }  // nothing of it shows; only the colour is kept
    if (REX_LOAD_U32(dst + 92) - REX_LOAD_U32(dst + 88) < verts) Flush(ctx, base);
    const uint32_t at = REX_LOAD_U32(dst + 88);
    std::memcpy(REX_RAW_ADDR(REX_LOAD_U32(dst + 84) + 32 * at), quad, 32 * verts);
    REX_STORE_U32(dst + 88, at + verts);
    if (at + verts + 3 > REX_LOAD_U32(dst + 92)) Flush(ctx, base);
    pending = true;
  }
  void Compare(uint8_t* base, uint32_t before) {  // the game has just drawn the sprite that Make() worked out
    const uint32_t count = REX_LOAD_U32(dst + 88);
    if (outside) {
      ++checked;
      if (count != before && ++bad <= 20) Bj3FxDrawReport(checked, bad, "direct: outside, but drawn", float(before), float(count));
      return;
    }
    if (count < verts) return;  // the batch was sent off
    ++checked;
    const uint8_t* const a = reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(dst + 84) + 32 * (count - verts)));
    auto word = [](const uint8_t* p) { uint32_t v; std::memcpy(&v, p, 4); return __builtin_bswap32(v); };
    auto real = [&](const uint8_t* p) { const uint32_t v = word(p); float f; std::memcpy(&f, &v, 4); return f; };
    static constexpr const char* kWhat[8] = {"direct x", "direct y", "direct z", "direct rhw", "direct colour", "direct specular", "direct u", "direct v"};
    bool wrong = false;
    for (int i = 0; i < int(8 * verts) && !wrong; ++i) {
      const uint8_t *p = a + 4 * i, *q = quad + 4 * i;
      const int k = i & 7;
      if (k < 2 ? std::fabs(real(p) - real(q)) <= 0.01f : k > 5 && verts_cut ? std::fabs(real(p) - real(q)) <= 1e-4f : word(p) == word(q)) continue;
      wrong = true;
      if (++bad <= 20) Bj3FxDrawReport(checked, bad, kWhat[k], k == 4 || k == 5 ? float(word(p)) : real(p), k == 4 || k == 5 ? float(word(q)) : real(q));
    }
    if (!wrong && blit::BoundTex(base, REX_LOAD_U32(dst + 116)) != tex && ++bad <= 20) Bj3FxDrawReport(checked, bad, "direct texture", 0, 0);
    if (checked % 20000 == 0) Bj3FxDrawReport(checked, bad, nullptr, float(game), 0);
  }
  void End(uint8_t* base) {
    if (pending)  // the graphics object keeps the last sprite's colour
      for (int i = 0; i < 4; ++i) { REX_STORE_U32(g + 80 + 4 * i, uint32_t(own[i])); REX_STORE_U32(g + 64 + 4 * i, uint32_t(out[i])); }
    if (!img) return;
    n = REX_LOAD_U32(dst + 88);
    buf = REX_LOAD_U32(dst + 84);
    if (n < 6) img = 0;
    else std::memcpy(tail, REX_RAW_ADDR(buf + 32 * (n - 1)), 32);
  }
};
inline Direct s_direct;

struct Emitter {
  PPCContext& ctx;
  uint8_t* base;
  uint32_t fx, graphics, layer, emitter, list, frame;  // frame: our guest stack frame
  bool pass;
  float now;
  uint32_t def, shared;  // the emitter's definition; the list's "shared" flag (+13)
  int32_t tint[4];
  bool tinted;
  Matrix place;
  Once<float> size_x, size_y, turn, zoom, tint_amount, opacity, layer_turn;
  Once<Angle> spin, layer_spin;
  Once<Point> origin, layer_place;

  float At(uint32_t c, float empty) { return Curve(ctx, base, c, now, empty); }
  Point PointAt(uint32_t c) {
    const uint64_t lr = ctx.lr;
    ctx.r3.u64 = frame + 96;
    ctx.r4.u64 = c;
    ctx.f1.f64 = now;
    ctx.lr = 0x82454F7Cu;
    sub_824516A0(ctx, base);
    ctx.lr = lr;
    return {F(base, ctx.r3.u32), F(base, ctx.r3.u32 + 4)};
  }
  Point Origin() {
    return origin([&] {
      const uint64_t lr = ctx.lr;
      ctx.r3.u64 = frame + 96;
      ctx.r4.u64 = fx;
      ctx.r5.u64 = emitter;
      ctx.r6.u64 = shared ? 0 : 1;
      ctx.lr = 0x82454E2Cu;
      sub_82451BF0(ctx, base);
      const uint32_t r = ctx.r3.u32;
      ctx.lr = lr;
      return Point{F(base, r), F(base, r + 4)};
    });
  }
  float Turn() { return turn([&] { return At(def + 1208, 0.0f); }); }
  const Angle& Spin() { return spin([&] { return SinCos(Turn() * kRad); }); }

  void Transform(uint32_t p, uint32_t kind, uint32_t inst, int32_t w, int32_t h) {  // sub_82454730
    constexpr float kRad2 = 0.017453279346227646f;
    const bool follow = REX_LOAD_U8(kind + 2174) != 0, along = REX_LOAD_U8(kind + 2176) != 0;
    const float life = F(base, p + 184);
    const uint32_t parent = REX_LOAD_U32(p + 20);
    if (follow) {
      const float sx = shared ? At(inst + 788, 0.0f) : size_x([&] { return At(def + 296, 0.0f); });
      SetF(base, p + 108, (At(kind + 188, 0.0f) + F(base, p + 72)) * sx);
      const float sy = shared ? At(inst + 864, 0.0f) : size_y([&] { return At(def + 1436, 0.0f); });
      SetF(base, p + 112, (At(kind + 1936, 0.0f) + F(base, p + 76)) * sy);
    }
    constexpr float kLeast = 0.10000000149011612f;
    float a = Curve(ctx, base, kind + 1252, life, 0.0f) * F(base, p + 108);
    float b = Curve(ctx, base, kind + 2088, life, 0.0f) * F(base, p + 112);
    if (!(a > kLeast)) a = kLeast;
    if (!(b > kLeast)) b = kLeast;
    const float fw = float(w), fh = float(h), big = float(w > h ? w : h), inv = 1.0f / big;
    const float zx = inv * a * 2.0f, zy = inv * b * 2.0f;

    Matrix r = kIdentity;
    if (Turn() != 0.0f) Rotate(r, Spin());
    if (parent && F(base, parent + 64) != 0.0f) Rotate(r, -F(base, parent + 64));

    Matrix m = kIdentity;
    m.m[2] = -(F(base, kind + 2164) * fw * (big / fw));
    m.m[5] = -(F(base, kind + 2168) * fh * (big / fh));
    const float fx0 = REX_LOAD_U8(kind + 2192) ? -zx : zx, fy0 = REX_LOAD_U8(kind + 2193) ? -zy : zy;
    for (int i = 0; i < 3; ++i) { m.m[i] *= fx0; m.m[3 + i] *= fy0; }
    if (F(base, p + 64) != 0.0f) Rotate(m, F(base, p + 64));
    const float k = F(base, kind + 2188);
    if (along) {
      const float angle = parent ? (F(base, parent + 64) - F(base, p + 120)) * k : k * Turn() * kRad2;
      if (angle != 0.0f) Rotate(m, angle);
    }
    if (follow && (!REX_LOAD_U8(kind + 2220) || along)) Rotate(m, Spin());

    Point at{F(base, p + 24), F(base, p + 28)};
    if (along) {
      Matrix t = kIdentity;
      Rotate(t, F(base, p + 120));
      const Point q = Apply(r, Apply(t, at));
      at = {q.x * k + (1.0f - k) * at.x, q.y * k + (1.0f - k) * at.y};
    }
    m.m[2] += at.x;
    m.m[5] += at.y;
    if (follow) {
      const float z = shared ? At(inst + 1320, 0.0f) : zoom([&] { return At(def + 752, 0.0f); });
      SetF(base, p + 104, At(inst + 1320, 1.0f) * z);
    }
    const float z = F(base, p + 104);
    if (z != 1.0f)
      for (int i = 0; i < 6; ++i) m.m[i] *= z;

    Point off{F(base, p + 40), F(base, p + 44)};
    if (follow) {
      const Point q = Apply(r, {F(base, p + 32), F(base, p + 36)}), o = Origin();
      off = {o.x + q.x, o.y + q.y};
    } else if (along && !REX_LOAD_U8(list + 12)) {
      Point q;
      if (parent) {
        q = {F(base, parent + 24) + (F(base, parent + 32) + F(base, parent + 48)),
             F(base, parent + 28) + (F(base, parent + 36) + F(base, parent + 52))};
      } else {
        const Point o = Origin();
        q = Apply(r, {F(base, p + 32), F(base, p + 36)});
        q = {q.x + o.x, q.y + o.y};
      }
      off = {k * q.x + (1.0f - k) * off.x, k * q.y + (1.0f - k) * off.y};
    }
    m.m[2] += off.x;
    m.m[5] += off.y;
    SetF(base, p + 48, off.x);
    SetF(base, p + 52, off.y);

    const uint32_t ld = REX_LOAD_U32(layer);
    const Point lp = layer_place([&] {
      const Point q = PointAt(ld + 92);
      return Point{q.x - F(base, ld + 160), q.y - F(base, ld + 164)};
    });
    m.m[2] += lp.x;
    m.m[5] += lp.y;
    const float lt = layer_turn([&] { return At(ld + 168, 0.0f); });
    if (lt != 0.0f) Rotate(m, layer_spin([&] { return SinCos(lt * kRad); }));
    for (int i = 0; i < 9; ++i) SetF(base, p + 128 + 4 * i, m.m[i]);
    SetF(base, p + 164, z * z * (zx * zy));
  }

  // False: the particle draws nothing (wrong pass, or no opacity).
  bool Make(uint32_t p, Sprite& s) {
    const uint32_t kind = REX_LOAD_U32(p + 8), inst = REX_LOAD_U32(p + 12);
    const bool additive = REX_LOAD_U8(kind + 2173) != 0;
    if (pass && !(additive && REX_LOAD_U8(kind + 2175))) return false;
    s.particle = p;
    s.mode = additive && !pass;
    const float life = F(base, p + 184);

    // image and the part of it
    const uint32_t images = REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(fx + 2760) + 20) + 4 * REX_LOAD_U32(kind + 32));
    const uint32_t cells = REX_LOAD_U32(images + 28);
    const int32_t cell = I(base, p + 168);
    const bool single = int32_t(REX_LOAD_U32(images + 32) - cells) / 12 != 0;
    const uint32_t ref = REX_LOAD_U32(single ? cells + 12 * cell : images + 44);
    s.image = ref ? REX_LOAD_U32(ref) : 0;
    if (!s.image) return false;
    int32_t w = I(base, s.image + 44), h = I(base, s.image + 48), x = 0, y = 0, cut = 0;
    if (!single) {
      const int32_t cols = I(base, s.image + 56), rows = I(base, s.image + 52);
      if (!cols || !rows) return false;
      w /= cols;
      h /= rows;
      x = (cell % cols) * w;
      y = (cell / cols) * h;
      cut = REX_LOAD_U8(images + 60) ? 2 : 0;
    }
    s.rect[0] = uint32_t(x); s.rect[1] = uint32_t(y); s.rect[2] = uint32_t(w); s.rect[3] = uint32_t(h);
    if (w - cut == 0 || h - cut == 0) return false;

    // colour
    uint32_t c = 0;
    const uint32_t keys = REX_LOAD_U32(kind + 2240);
    const int32_t n = int32_t(REX_LOAD_U32(kind + 2244) - keys) >> 3;
    if (REX_LOAD_U8(kind + 2204) && REX_LOAD_U8(kind + 2217)) {  // one of the colours, picked at birth
      if (n > 0) {
        float at = F(base, p + 116) * float(n);
        if (!(at < float(n - 1))) at = float(n - 1);
        c = REX_LOAD_U32(keys + 8 * (uint32_t(int32_t(at)) % uint32_t(n)));
      }
    } else if (REX_LOAD_U8(kind + 2204)) {
      c = Gradient(base, kind + 2240, F(base, p + 116));
    } else if (REX_LOAD_U8(kind + 2205)) {  // one after the other
      const int32_t every = I(base, kind + 2212);
      if (n > 0 && every) c = REX_LOAD_U32(keys + 8 * (uint32_t((I(base, p + 16) / every) % n) % uint32_t(n)));
    } else {
      c = Gradient(base, kind + 2240, Repeat(base, kind + 2196, life));
    }
    const uint32_t own = REX_LOAD_U32(p + 192);
    if (REX_LOAD_U8(kind + 2206)) c = (own & 0x00FFFFFFu) | (c & 0xFF000000u);
    if (REX_LOAD_U8(kind + 2208)) c = (own & 0xFF000000u) | (c & 0x00FFFFFFu);
    const float amount = At(inst + 1548, 1.0f) * tint_amount([&] { return At(def + 904, 0.0f); });
    const uint32_t ec = ((((REX_LOAD_U32(emitter + 116) << 8 | REX_LOAD_U32(emitter + 104)) << 8) | REX_LOAD_U32(emitter + 108)) << 8) | REX_LOAD_U32(emitter + 112);
    c = Blend(c, ec, amount);
    const uint32_t alpha = Gradient(base, kind + 2256, Repeat(base, kind + 2200, life));
    const float fade = At(kind + 1708, 0.0f) * opacity([&] { return At(def + 828, 0.0f); });
    s.opacity = At(inst + 1396, 1.0f) * float(alpha) * fade;
    const uint32_t a = uint32_t(int32_t(s.opacity)) & 255u;
    if (pass) c = 0;
    s.colour[0] = (c >> 16) & 255; s.colour[1] = (c >> 8) & 255; s.colour[2] = c & 255; s.colour[3] = int32_t(a);
    if (tinted)
      for (int i = 0; i < 4; ++i) s.colour[i] = s.colour[i] * tint[i] / 255;
    if (s.colour[3] == 0) return false;

    Transform(p, kind, inst, w - cut, h - cut);
    Matrix m;
    for (int i = 0; i < 9; ++i) m.m[i] = F(base, p + 128 + 4 * i);
    s.m = Mul(place, m);
    return true;
  }

  void Draw(const Sprite& s) {
    if (g_bj3_fx_capture) { g_bj3_fx_capture(s.rect, s.image, s.mode, s.colour, s.m.m); Done(s); return; }
    const uint32_t p = s.particle;
    REX_STORE_U32(graphics + 100, s.mode);
    const bool ready = s_direct.Make(ctx, base, s, frame), compare = ready && Direct::Check();
    if (ready && !compare) {
      s_direct.Append(ctx, base);
      Done(s);
      return;
    }
    ++s_direct.game;
    const uint32_t before = REX_LOAD_U32(s_direct.dst + 88);
    for (int i = 0; i < 4; ++i) {
      REX_STORE_U32(frame + 80 + 4 * i, uint32_t(s.colour[i]));
      REX_STORE_U32(frame + 112 + 4 * i, s.rect[i]);
    }
    for (int i = 0; i < 9; ++i) SetF(base, frame + 144 + 4 * i, s.m.m[i]);
    REX_STORE_U32(frame + 180, 0x00010000u);  // a plain matrix, nothing left to work out
    ctx.r3.u64 = graphics;
    ctx.r4.u64 = frame + 80;
    ctx.lr = 0x82455544u;
    sub_8240BB58(ctx, base);
    ctx.r3.u64 = graphics; ctx.r4.u64 = s.image; ctx.r5.u64 = frame + 144; ctx.r6.u64 = frame + 112;
    ctx.f1.f64 = 0.0;
    ctx.f2.f64 = 0.0;
    ctx.lr = 0x824555C0u;
    if (Bj3FxSizeOk(base, frame + 144, frame + 112, fx, p)) {
      Bj3FxSprite(ctx, base);
      if (compare) s_direct.Compare(base, before);
      s_direct.Learn(base, s.image, s.mode, before);
    }
    Done(s);
  }
  void Done(const Sprite& s) {
    const uint32_t p = s.particle;
    const float area = std::fabs(F(base, p + 164)) * float(I(base, s.image + 48) * I(base, s.image + 44)) + float(I(base, fx + 2876));
    REX_STORE_U32(fx + 2876, uint32_t(area >= 2147483648.0f ? INT32_MAX : int32_t(area)));
    REX_STORE_U8(p + 188, 1);
  }
};

// --- check mode (main thread) ---
struct Expected { Sprite s; uint32_t f[15]; };
inline std::vector<Expected> s_expected;
inline size_t s_next = 0;
inline uint64_t s_sprites = 0, s_bad = 0, s_faint = 0;
constexpr uint32_t kStored[15] = {48, 52, 104, 108, 112, 128, 132, 136, 140, 144, 148, 152, 156, 160, 164};
inline void Differs(const char* what, float want, float got) {
  if (++s_bad <= 20) Bj3FxDrawReport(s_sprites, s_bad, what, want, got);
}
// At the recompiled code's sprite call: graphics r3, image r4, matrix r5, rectangle r6.
inline void Captured(uint8_t* base, uint32_t g, uint32_t image, uint32_t matrix, uint32_t rect, uint32_t p) {
  if (!CheckOn() || !On()) return;
  ++s_sprites;
  // An opacity of 1 of 255 in one code and 0 in the other (rounding): one of them skips the sprite. Counted apart.
  while (s_next < s_expected.size() && s_expected[s_next].s.particle != p && s_expected[s_next].s.colour[3] <= 1) { ++s_next; ++s_faint; }
  if ((s_next >= s_expected.size() || s_expected[s_next].s.particle != p) && I(base, g + 92) <= 1) { ++s_faint; return; }
  if (s_next >= s_expected.size()) { Differs("sprite only in the game, opacity", float(I(base, g + 92)), 0); return; }
  const Expected& e = s_expected[s_next++];
  if (e.s.particle != p) { Differs("other particle", 0, 0); return; }
  if (e.s.image != image) Differs("image", 0, 0);
  if (e.s.mode != REX_LOAD_U32(g + 100)) Differs("blend mode", float(REX_LOAD_U32(g + 100)), float(e.s.mode));
  for (int i = 0; i < 4; ++i) {
    if (e.s.rect[i] != REX_LOAD_U32(rect + 4 * i)) Differs("rectangle", float(I(base, rect + 4 * i)), float(int32_t(e.s.rect[i])));
    const int32_t want = I(base, g + 80 + 4 * i);
    if (std::abs(want - e.s.colour[i]) > 1) Differs("colour", float(want), float(e.s.colour[i]));
  }
  auto near = [](float want, float got) { return std::fabs(want - got) <= 2e-3f * std::fmax(1.0f, std::fabs(want)); };
  for (int i = 0; i < 9; ++i)
    if (!near(F(base, matrix + 4 * i), e.s.m.m[i])) Differs("matrix", F(base, matrix + 4 * i), e.s.m.m[i]);
  for (int i = 0; i < 15; ++i) {
    float got;
    std::memcpy(&got, &e.f[i], 4);
    if (!near(F(base, p + kStored[i]), got)) Differs("stored value", F(base, p + kStored[i]), got);
  }
  if (s_sprites % 20000 == 0) Bj3FxDrawReport(s_sprites, s_bad, nullptr, float(s_faint), 0);
}

inline bool Hook(PPCContext& ctx, uint8_t* base) {  // true: done
  if (!On()) return false;
  const uint32_t emitter = ctx.r6.u32, sp = ctx.r1.u32;
  const bool check = CheckOn();
  if (check) {  // what the recompiled code drew for the emitter before this one
    for (; s_next < s_expected.size(); ++s_next) {
      const Sprite& x = s_expected[s_next].s;
      const float whole = std::nearbyint(x.opacity / 256.0f) * 256.0f;
      static int said = 0;
      if (said++ < 20) std::fprintf(stderr, "[fxdcheck] only native: opacity %.6f, drawn %d\n", double(x.opacity), int(x.colour[3]));
      if (x.colour[3] <= 1 || std::fabs(x.opacity - whole) < 0.01f) ++s_faint;  // rounding around 0 or 256
      else Differs("sprite only in the native code, opacity", 0, float(s_expected[s_next].s.colour[3]));
    }
    s_expected.clear();
    s_next = 0;
  }
  if (!REX_LOAD_U8(emitter + 36)) return true;
  const uint32_t frame = (sp - 256) & ~15u;
  Emitter e{ctx, base, ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, emitter, ctx.r7.u32, frame, (ctx.r8.u32 & 255u) != 0};
  e.now = F(base, e.fx + 2816);
  e.def = REX_LOAD_U32(emitter + 32);
  e.shared = REX_LOAD_U8(e.list + 13);
  e.tinted = false;
  for (int i = 0; i < 4; ++i) {
    e.tint[i] = I(base, e.layer + 24 + 4 * i) * I(base, e.fx + 2884 + 4 * i) / 255;
    e.tinted = e.tinted || e.tint[i] != 255;
  }
  for (int i = 0; i < 9; ++i) e.place.m[i] = F(base, e.fx + 2924 + 4 * i);
  const uint64_t lr = ctx.lr;
  const PPCRegister r3 = ctx.r3, r4 = ctx.r4, r5 = ctx.r5, r6 = ctx.r6, r7 = ctx.r7, r8 = ctx.r8;
  REX_STORE_U32(frame, sp);
  ctx.r1.u32 = frame;
  s_dry = check;
  // A glow of a few large sprites (star gem flare: ~3) flashes when some are left out: only dense groups are thinned (2026-12-19).
  const bool whole = !check && REX_LOAD_U32(e.list + 8) <= kWholeGroup;
  if (!check) s_direct.Begin(base, e.graphics);
  for (uint32_t p = REX_LOAD_U32(e.list), next; p; p = next) {
    next = REX_LOAD_U32(p + 4);
    if (!check) { ++g_bj3_fx_particles; ++g_bj3_fx_cur->walked; }
    if (!whole && !::bejeweled3::hot::ParticleKeep(p)) {
      if (!check) REX_STORE_U8(p + 188, 1);
      continue;
    }
    if (check) {
      uint8_t before[196];
      std::memcpy(before, REX_RAW_ADDR(p), 196);
      Expected x;
      if (e.Make(p, x.s)) {
        for (int i = 0; i < 15; ++i) x.f[i] = REX_LOAD_U32(p + kStored[i]);
        s_expected.push_back(x);
      }
      std::memcpy(REX_RAW_ADDR(p), before, 196);
      continue;
    }
    Sprite s;
    if (!e.Make(p, s)) continue;
    ++g_bj3_fx_drawn;
    ++g_bj3_fx_cur->drawn;
    g_bj3_fx_cur->additive += s.mode;
    e.Draw(s);
  }
  if (!check) s_direct.End(base);
  ctx.r1.u32 = sp;
  ctx.lr = lr;
  if (!check) return true;
  ctx.r3 = r3; ctx.r4 = r4; ctx.r5 = r5; ctx.r6 = r6; ctx.r7 = r7; ctx.r8 = r8;
  return false;  // the recompiled code draws; Captured() compares
}
}  // namespace bejeweled3::fxdraw
