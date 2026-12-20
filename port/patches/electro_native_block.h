// bejeweled3-vita (apply_vita_electro_native.py, 2026-12-19): the electricity round a time gem (Lightning mode), the bolt loop of sub_829DA720.
// The game draws every piece of every bolt with two calls, outline picture and middle picture in turn, so nothing can be batched: ~80 draws a gem, 324 a
// frame with four gems on the board, and it asks the same two curves ten times a piece. Here the pieces are worked out once; all outlines go out together,
// then all middles. The blending is additive, so the order does not change the picture. Off: ux0:data/bejeweled3/noelectro.txt.
#pragma once
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

REX_EXTERN(__imp__sub_82420BD8);  // a curve's value now
REX_EXTERN(__imp__sub_82A16358);  // the board's gem with this number
REX_EXTERN(__imp__sub_8240C688);  // Graphics::DrawTrianglesTex

void Bj3ElectroReport(uint64_t direct, uint64_t game);  // bejeweled3_frame_hooks.cpp

namespace bejeweled3::electro {
constexpr uint32_t kVertex = 32, kPiece = 18 * kVertex, kAtOnce = 32;
struct Corner { float x, y; uint32_t colour; uint8_t u, v; };  // u in halves
struct Piece { Corner c[8]; };
struct Shape {  // the pieces of one gem's bolts; used for 50 ms (they tremble 15 to 20 times a second instead of 30, 2026-12-20), moved along with the gem
  std::vector<Piece> out[2];
  uint32_t effect = 0, pose = 0, at = 0;
  float mx = 0, my = 0, alpha = 0;
};
inline Shape s_shapes[12];
inline uint32_t Ms() { return uint32_t(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count()); }
inline uint64_t s_direct = 0, s_game = 0;
inline bool On() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/noelectro.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
inline uint32_t Be(float f) { uint32_t v; std::memcpy(&v, &f, 4); return __builtin_bswap32(v); }

// sub_829D92F8: a line as three quads, its ends w longer (only in x, like the game)
inline void Line(std::vector<Piece>& out, float x0, float y0, float x1, float y1, float w, uint32_t c0, uint32_t c1) {
  const float dx = x1 - x0, dy = y1 - y0, len = std::sqrt(dx * dx + dy * dy);
  const float c = len > 0.0f ? dx / len : 1.0f, s = len > 0.0f ? dy / len : 0.0f, nx = -s * w, ny = c * w, a0 = x0 - c * w, a1 = x1 + c * w;
  out.push_back({{{a0 + nx, y0 + ny, c0, 0, 0}, {a0 - nx, y0 - ny, c0, 0, 1}, {x0 + nx, y0 + ny, c0, 1, 0}, {x0 - nx, y0 - ny, c0, 1, 1},
                  {x1 + nx, y1 + ny, c1, 1, 0}, {x1 - nx, y1 - ny, c1, 1, 1}, {a1 + nx, y1 + ny, c1, 2, 0}, {a1 - nx, y1 - ny, c1, 2, 1}}});
}
inline constexpr uint8_t kOrder[18] = {0, 1, 2, 1, 2, 3, 2, 3, 4, 3, 4, 5, 4, 5, 6, 5, 6, 7};

struct Place { float dx = 0, dy = 0, u0 = 0, us = 1, v0 = 0, vs = 1; uint32_t z = 0, rhw = 0, spec = 0; };
inline void Put(uint32_t* o, const Piece& p, const Place& at) {
  uint32_t v[8][8];
  for (int i = 0; i < 8; ++i) {
    const Corner& c = p.c[i];
    const uint32_t q[8] = {Be(c.x + at.dx), Be(c.y + at.dy), at.z, at.rhw, __builtin_bswap32(c.colour), at.spec, Be(at.u0 + at.us * 0.5f * float(c.u)), Be(at.v0 + at.vs * float(c.v))};
    std::memcpy(v[i], q, 32);
  }
  for (uint8_t i : kOrder) { std::memcpy(o, v[i], 32); o += 8; }
}

// 2026-12-20: all pieces but the first as one bar of 6 corners instead of three rectangles: the rounded ends lie under the next piece and were two thirds of
// the corners (46 KB a gem in every frame). The bar reaches half way into where the ends were. Off: electrofull.txt.
inline void Bar(uint32_t* o, const Piece& p, const Place& at) {
  uint32_t v[4][8];
  for (int i = 0; i < 4; ++i) {
    const Corner &a = p.c[i < 2 ? i : i + 2], &b = p.c[i < 2 ? i + 2 : i + 4];
    const uint32_t q[8] = {Be((a.x + b.x) * 0.5f + at.dx), Be((a.y + b.y) * 0.5f + at.dy), at.z, at.rhw, __builtin_bswap32(a.colour), at.spec,
                           Be(at.u0 + at.us * 0.5f), Be(at.v0 + at.vs * float(a.v))};
    std::memcpy(v[i], q, 32);
  }
  for (int i : {0, 1, 2, 1, 2, 3}) { std::memcpy(o, v[i], 32); o += 8; }
}
inline bool Full() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/electrofull.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  return on;
}

// n pieces through the game's own call
inline void Game(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t image, const Piece* p, uint32_t n) {
  const PPCContext saved = ctx;
  const uint32_t at = (saved.r1.u32 - 256 - kAtOnce * kPiece) & ~31u, frame = at - 256;
  Place plain;
  plain.rhw = Be(1.0f);
  for (uint32_t i = 0; i < n; i += kAtOnce) {
    const uint32_t m = std::min(kAtOnce, n - i);
    for (uint32_t k = 0; k < m; ++k) Put(reinterpret_cast<uint32_t*>(REX_RAW_ADDR(at + k * kPiece)), p[i + k], plain);
    ctx = saved;
    REX_STORE_U32(frame, saved.r1.u32);
    ctx.r1.u64 = frame;
    ctx.r3.u64 = g, ctx.r4.u64 = image, ctx.r5.u64 = at, ctx.r6.u64 = m * 6;
    ctx.lr = 0x829DB0A8u;
    __imp__sub_8240C688(ctx, base);
  }
  ctx = saved;
}

// The first piece the game's way: it sets the device's state and shows, in the vertices it leaves in the device's batch (+84 vertices, +88 count, +92 room), how it
// moves places and texture coordinates. The others go straight into the batch. Anything unexpected (clipped, turned, sent off in between): all the game's way.
inline void Send(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t image, std::vector<Piece>& out) {
  if (out.empty()) return;
  Game(ctx, base, g, image, out.data(), 1);
  const uint32_t dev = REX_LOAD_U32(g + 112), n = uint32_t(out.size()), room = REX_LOAD_U32(dev + 92);
  uint32_t count = REX_LOAD_U32(dev + 88), done = 1;
  Place at;
  bool good = n > 1 && count >= 18 && room >= 36;
  if (good) {
    uint32_t v[18][8];
    std::memcpy(v, REX_RAW_ADDR(REX_LOAD_U32(dev + 84) + kVertex * (count - 18)), sizeof v);
    auto f = [&](int i, int k) { const uint32_t w = __builtin_bswap32(v[i][k]); float r; std::memcpy(&r, &w, 4); return r; };
    const Piece& p = out[0];
    at.dx = f(0, 0) - p.c[0].x, at.dy = f(0, 1) - p.c[0].y;
    at.u0 = f(0, 6), at.us = f(17, 6) - at.u0, at.v0 = f(0, 7), at.vs = f(17, 7) - at.v0;
    at.z = v[0][2], at.rhw = v[0][3], at.spec = v[0][5];
    for (int i = 0; i < 18 && good; ++i) {
      const Corner& c = p.c[kOrder[i]];
      good = std::fabs(f(i, 0) - c.x - at.dx) < 0.02f && std::fabs(f(i, 1) - c.y - at.dy) < 0.02f && std::fabs(f(i, 6) - at.u0 - at.us * 0.5f * float(c.u)) < 0.001f &&
             std::fabs(f(i, 7) - at.v0 - at.vs * float(c.v)) < 0.001f && v[i][4] == __builtin_bswap32(c.colour);
    }
  }
  if (good) {
    const PPCContext saved = ctx;
    const uint32_t corners = Full() ? 18 : 6;
    for (; done < n; ++done) {
      count = REX_LOAD_U32(dev + 88);
      if (count + corners + 3 > room) {
        ctx.r3.u64 = dev;
        ctx.lr = 0x82566688u;
        REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dev) + 336));
        ctx = saved;
        count = REX_LOAD_U32(dev + 88);
        if (count + corners + 3 > room) break;
      }
      uint32_t* const o = reinterpret_cast<uint32_t*>(REX_RAW_ADDR(REX_LOAD_U32(dev + 84) + kVertex * count));
      if (corners == 6) Bar(o, out[done], at); else Put(o, out[done], at);
      REX_STORE_U32(dev + 88, count + corners);
    }
  }
  if (done < n) Game(ctx, base, g, image, out.data() + done, n - done);
  s_direct += done - 1, s_game += n - done;
}

// effect: the time gem's effect; g: Graphics (additive already set); pose: the gem's turning picture; cx, cy: its corner; alpha: the whole effect's
inline bool Bolts(PPCContext& ctx, uint8_t* base, uint32_t effect, uint32_t g, uint32_t pose, int32_t cx, int32_t cy, float alpha) {
  if (!On()) return false;
  auto lf = [&](uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; };
  auto curve = [&](uint32_t a) { const PPCContext saved = ctx; ctx.r3.u64 = a; __imp__sub_82420BD8(ctx, base); const double v = ctx.f1.f64; ctx = saved; return float(v); };
  const uint32_t bolts = REX_LOAD_U32(effect + 464), end = REX_LOAD_U32(effect + 468), gem = REX_LOAD_U32(effect + 480);
  const int32_t height = int32_t(REX_LOAD_U32(REX_LOAD_U32(0x82FB0000u + 9180) + 2160));
  const float h = float(height), k = h * (1.0f / 1200.0f), mx = float((cx + 64) * height / 1200), my = float((cy + 64) * height / 1200);
  const uint32_t now = Ms();
  Shape* have = nullptr;
  for (Shape& s : s_shapes) if (s.effect == effect) { have = &s; break; }
  if (!have) have = &*std::min_element(s_shapes, s_shapes + 12, [&](const Shape& a, const Shape& b) { return now - a.at > now - b.at; });  // the one unused for longest
  auto& s_out = have->out;
  auto send = [&] {
    Send(ctx, base, g, REX_LOAD_U32(0x82FB0000u - 12412), s_out[0]);
    Send(ctx, base, g, REX_LOAD_U32(0x82FB0000u - 10116), s_out[1]);
    static uint32_t calls = 0;
    if (++calls == 200) Bj3ElectroReport(s_direct, s_game);
    return true;
  };
  if (have->effect == effect && have->pose == pose && now - have->at < 50 && std::fabs(have->alpha - alpha) < 0.05f) {
    const float ax = mx - have->mx, ay = my - have->my;
    if (ax != 0.0f || ay != 0.0f) for (auto& o : s_out) for (Piece& p : o) for (Corner& c : p.c) c.x += ax, c.y += ay;
    have->mx = mx, have->my = my;
    return send();
  }
  have->effect = effect, have->pose = pose, have->at = now, have->mx = mx, have->my = my, have->alpha = alpha;
  s_out[0].clear(), s_out[1].clear();
  const float round = curve(effect + 488), grow = curve(effect + 608), ring = h * 0.04f * round, own = float(lf(effect + 76)) * 255.0f;
  const uint32_t shape = 0x821E2510u + ((pose * 7 + gem) << 10);  // the gem's outline: 256 distances, one turn
  constexpr float kTurn = 6.2831855f;
  auto radius = [&](float a) {  // sub_82992520 and the circle it turns into
    while (a >= kTurn) a -= kTurn;
    while (a < 0.0f) a += kTurn;
    const float t = a * 40.743664f;
    const int i = int(t);
    const float r = i < 0 ? lf(shape) : i >= 255 ? lf(shape + 1020) : lf(shape + 4 * i) * (1.0f - (t - float(i))) + lf(shape + 4 * i + 4) * (t - float(i));
    return (1.0f - round) * r + ring;
  };
  auto shade = [&](uint32_t rgb, int a) { return uint32_t(int(float(a) * alpha)) << 24 | rgb; };
  for (uint32_t b = bolts; b + 92 <= end; b += 92) {
    const bool high = REX_LOAD_U8(b + 16), link = REX_LOAD_U8(b + 17), steady = high || link;
    const uint32_t table = (high ? 0x82FB25F0u : 0x82FB2670u) + (gem << 4);
    const uint32_t rgb = (REX_LOAD_U32(table) & 255) << 16 | (REX_LOAD_U32(table + 4) & 255) << 8 | (REX_LOAD_U32(table + 8) & 255);
    const float a0 = lf(b), a1 = lf(b + 8);
    const float r0 = grow * radius(a0), r1 = radius(a1);
    const float sx = std::cos(a0) * r0, sy = std::sin(a0) * r0;
    float ex = std::cos(a1) * r1 * grow, ey = std::sin(a1) * r1 * grow;
    if (link) {
      const PPCContext saved = ctx;
      ctx.r3.u64 = REX_LOAD_U32(REX_LOAD_U32(effect + 456) + 160), ctx.r4.u64 = REX_LOAD_U32(b + 20);
      __imp__sub_82A16358(ctx, base);
      const uint32_t other = ctx.r3.u32;
      ctx = saved;
      if (other) ex = (lf(other + 16) - float(cx)) / k + std::cos(a1) * r1, ey = (lf(other + 20) - float(cy)) / k + std::sin(a1) * r1;
    }
    const int32_t n = int32_t(REX_LOAD_U32(b + 88));
    if (n < 0 || n > 64) continue;
    const float wide = h * (link ? 1.0f / 150.0f : high ? 0.0075f : 0.005f), narrow = h * (steady ? 1.0f / 150.0f : 0.005f);
    float px = sx, py = sy, before = 0.0f;
    for (int32_t i = 0; i <= n; ++i) {
      const float t = float(i + 1) / float(n + 1), mid = i < n ? lf(b + 24 + 4 * i) : 0.0f;
      float x, y;
      if (steady) {
        x = (1.0f - t) * sx + t * ex, y = (1.0f - t) * sy + t * ey;
        if (i < n) {
          const float dx = ex - px, dy = ey - py, len = std::sqrt(dx * dx + dy * dy);
          if (len > 0.0f) x += mid * dy / len, y += mid * dx / len; else y += mid;
        }
      } else {
        const float a = (1.0f - t) * a0 + t * a1, r = grow * (radius(a) + mid);
        x = std::cos(a) * r, y = std::sin(a) * r;
      }
      auto fade = [&](float most, float by, float m) { return int(std::max(2.0f, (most - m * by) * 255.0f)); };
      const int o0 = steady ? int(own) : fade(1.0f, 0.03f, before), o1 = steady ? int(own) : fade(1.0f, 0.03f, mid);
      int m0 = steady ? 255 : fade(0.85f, 0.04f, before), m1 = steady ? 255 : fade(0.85f, 0.04f, mid);
      if (high) m0 = int(m0 * 0.5f), m1 = int(m1 * 0.5f);
      const float x0 = k * px + mx, y0 = k * py + my, x1 = k * x + mx, y1 = k * y + my;
      Line(s_out[0], x0, y0, x1, y1, wide, shade(rgb, o0), shade(rgb, o1));
      Line(s_out[1], x0, y0, x1, y1, narrow, shade(0xFFFFFF, m0), shade(0xFFFFFF, m1));
      px = x, py = y, before = mid;
    }
  }
  return send();
}
}  // namespace bejeweled3::electro
