// bejeweled3-vita (apply_vita_fx_line.py, 2026-12-20): where on a line of points an effect puts a new particle (sub_82453CB8, emitters of shape 1: the ribbons of
// the Quest relics, outlines of gems and frames). The game works out every point's place twice and the line's length twice for each particle; here the line is
// measured once while the effect's clock stands, then a particle takes one random number (the same one) and a search. The same arithmetic, so the same place.
// effect +2816 clock; emitter's definition +1588/+1592 points of 68 bytes, +44 fixed places instead of random ones (left to the game).
// Off: ux0:data/bejeweled3/nofxline.txt. Check: fxlinecheck.txt, the game's loops run as well and are compared (Bj3FxLineReport).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(sub_824516A0);  // a point's place at a time
void Bejeweled3FxRand01(PPCContext& ctx, uint8_t* base);
void Bj3FxLineReport(uint32_t particles, uint32_t measured, uint32_t bad, double want, double got);

namespace bejeweled3::fxline {
constexpr uint32_t kMost = 384;  // points
struct Line { uint32_t def, points, count, clock, effect, total; int32_t from[kMost]; float length[kMost]; };
inline bool Switch(const char* name) { std::FILE* f = std::fopen(name, "rb"); if (f) std::fclose(f); return f != nullptr; }
// true: +80 of the frame has the piece of the line, `part` how far along it
inline bool Place(PPCContext& ctx, uint8_t* base, uint32_t def, uint32_t effect, double& part) {
  static const bool off = Switch("ux0:data/bejeweled3/nofxline.txt");
  if (off || REX_LOAD_U32(def + 44) != 0) return false;
  const uint32_t points = REX_LOAD_U32(def + 1588), count = (REX_LOAD_U32(def + 1592) - points) / 68, clock = REX_LOAD_U32(effect + 2816);
  if (count < 2 || count > kMost) return false;
  static Line lines[16];
  static uint32_t particles = 0, measured = 0;
  Line& l = lines[(def * 2654435761u) >> 28];
  if (l.def != def || l.points != points || l.count != count || l.clock != clock || l.effect != effect) {
    auto place = [&](uint32_t i, float* to) {
      const uint32_t at = ctx.r1.u32 + 88, x = (ctx.r3.u64 = at, ctx.r4.u64 = points + i * 68, ctx.fpscr.disableFlushMode(), ctx.f1.f64 = double(REX_LOAD_F32(effect + 2816)), ctx.lr = 0x824543A8u, sub_824516A0(ctx, base), REX_LOAD_U32(at)), y = REX_LOAD_U32(at + 4);
      std::memcpy(to, &x, 4), std::memcpy(to + 1, &y, 4);
    };
    l.def = def, l.points = points, l.count = count, l.clock = clock, l.effect = effect;
    float a[2], b[2];
    place(0, a);
    int32_t sum = 0;
    for (uint32_t i = 0; i + 1 < count; ++i) {
      place(i + 1, b);
      const float dx = b[0] - a[0], dy = b[1] - a[1], xx = dx * dx, len = float(std::fma(double(dy), double(dy), double(xx)));
      l.from[i] = sum, l.length[i] = len;
      const float end = float(sum) + len;
      sum = int32_t(end);
      a[0] = b[0], a[1] = b[1];
    }
    l.total = uint32_t(sum);
    ++measured;
  }
  ctx.r3.u64 = effect;
  ctx.lr = 0x8245449Cu;
  Bejeweled3FxRand01(ctx, base);
  const float along = float(ctx.f1.f64 * double(float(int32_t(l.total))));
  // the first piece with from <= along <= from + length; `from` never goes down
  const uint32_t n = count - 1;
  uint32_t i = 0, step = n;
  while (step > 1) { const uint32_t half = step / 2; if (float(l.from[i + half]) < along) i += half; step -= half; }
  while (i > 0 && !(along < float(l.from[i])) && !(along > float(l.from[i - 1]) + l.length[i - 1])) --i;
  while (i < n && (along < float(l.from[i]) || along > float(l.from[i]) + l.length[i])) ++i;
  static const bool check = Switch("ux0:data/bejeweled3/fxlinecheck.txt");
  if (check) {
    static uint32_t bad = 0;
    uint32_t w = 0;
    int32_t from = 0;
    for (; w < n; ++w) {  // the game's walk
      float p[4];
      for (uint32_t k = 0; k < 2; ++k) {
        ctx.r3.u64 = ctx.r1.u32 + 88, ctx.r4.u64 = points + (w + k) * 68, ctx.f1.f64 = double(REX_LOAD_F32(effect + 2816)), ctx.lr = 0x824544ECu;
        sub_824516A0(ctx, base);
        const uint32_t x = REX_LOAD_U32(ctx.r1.u32 + 88), y = REX_LOAD_U32(ctx.r1.u32 + 92);
        std::memcpy(p + 2 * k, &x, 4), std::memcpy(p + 2 * k + 1, &y, 4);
      }
      const float dx = p[2] - p[0], dy = p[3] - p[1], len = std::fma(dy, dy, dx * dx);
      if (!(along < float(from)) && !(along > float(from) + len)) break;
      from = int32_t(float(from) + len);
    }
    if (w != i) Bj3FxLineReport(particles, measured, ++bad, w, i);
    else if (particles % 500 == 499) Bj3FxLineReport(particles + 1, measured, bad, 0, 0);
  }
  ++particles;
  if (i >= n) { i = n - 1; part = 1.0; }  // the game would read past the line here; it does not happen
  else part = double((along - float(l.from[i])) / l.length[i]);
  REX_STORE_U32(ctx.r1.u32 + 80, i);
  return true;
}
}  // namespace bejeweled3::fxline
