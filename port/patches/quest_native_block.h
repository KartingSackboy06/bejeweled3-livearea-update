// bejeweled3-vita (apply_vita_quest.py, 2026-12-19): the Quest selection screen (the relics).
// Each of the five relics keeps ribbons (a strip of quads along a moving line, with particles round it). The game updates all five relics 100 times a
// second, though one is on the screen (two while turning), copies every ribbon's line into every emitter each time (six allocations a copy), and draws a
// ribbon two triangles a call. Here: a relic that is out of sight and not busy takes every 8th update; ribbon particles use the effects' normal rate
// (Bj3QuestEffect); the lines are handed over every 4th update; a ribbon is drawn in one call, the same triangles. Off: ux0:data/bejeweled3/noquest.txt.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(__imp__sub_8240C688);  // Graphics::DrawTrianglesTex
REX_EXTERN(sub_82420BD8);         // a curve's value now
REX_EXTERN(sub_8241E1F0);         // a curve has reached its end

bool Bj3RelicPlays(uint32_t relic);  // layers_block.cpp: this relic is drawn from its recorded loop

namespace bejeweled3::quest {
inline bool On() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/noquest.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
struct Turn { uint32_t relic, n, ribbons; };
inline Turn& Of(uint32_t relic) {
  static Turn table[8];
  for (Turn& t : table) if (t.relic == relic) return t;
  static uint32_t next = 0;
  const uint32_t i = next++ & 7;
  return table[i] = Turn{relic, i, ~0u};
}
// true: this relic waits for a later update. +1760 how much of it shows; +1852/+1856 pieces flying in; +12 state, 1 and 3: the game itself calls these busy
inline bool Wait(uint8_t* base, uint32_t relic) {
  if (!On()) return false;
  const uint64_t shows = REX_LOAD_U64(relic + 1760);
  const bool seen = shows != 0 && !(shows >> 63);
  const uint32_t state = REX_LOAD_U32(relic + 12);
  if (state == 1 || state == 3 || REX_LOAD_U32(relic + 1852) != REX_LOAD_U32(relic + 1856)) return false;
  if (seen) return Bj3RelicPlays(relic) && (Of(relic).n++ & 63) != 0;
  return (Of(relic).n++ & 7) != 0;
}
// true: the ribbons' lines go to their emitters at a later update; a new ribbon's at once
inline bool WaitLines(uint8_t* base, uint32_t relic) {
  if (!On()) return false;
  if (Bj3RelicPlays(relic)) return true;
  Turn& t = Of(relic);
  const uint32_t from = REX_LOAD_U32(relic + 1872), to = REX_LOAD_U32(relic + 1876);
  bool now = t.ribbons != to - from;
  t.ribbons = to - from;
  for (uint32_t p = from; p < to && !now; p += 4) now = REX_LOAD_U32(REX_LOAD_U32(p) + 852) < 12;
  return (t.n++ & 3) != 0 && !now;
}

// the lines of a relic's ribbons into their emitters (sub_82965650). The game makes every point a full copy of the first (six blocks of memory freed and
// taken again for each) and then puts the place in. Once that has been done and nothing was rebuilt, only the places are new. false: the game does it all.
// ribbon +40 its effect, +784 the line's points, +848 how many; effect +2760 its definition, +2764/+2768 layers of 88 bytes; layer +4/+8 emitters of 184;
// emitter +32 its definition, +1588/+1592 points of 68 bytes. (2026-12-20; check: questlinescheck.txt)
struct LinesSeen { uint32_t relic, sign, whole, quick; };
inline LinesSeen& LinesOf(uint32_t relic) {
  static LinesSeen table[8];
  for (LinesSeen& t : table) if (t.relic == relic) return t;
  static uint32_t next = 0;
  return table[next++ & 7] = LinesSeen{relic, 0, 0, 0};
}
template <class F>
inline bool LinesWalk(uint8_t* base, uint32_t relic, F&& each) {  // each(ribbon, emitter, points, how many)
  const uint32_t from = REX_LOAD_U32(relic + 1872), to = REX_LOAD_U32(relic + 1876);
  for (uint32_t p = from; p < to; p += 4) {
    const uint32_t ribbon = REX_LOAD_U32(p), fx = REX_LOAD_U32(ribbon + 40);
    if (!fx) continue;
    const uint32_t def = REX_LOAD_U32(fx + 2760), layers = REX_LOAD_U32(fx + 2764), n = (REX_LOAD_U32(fx + 2768) - layers) / 88;
    const uint32_t known = (REX_LOAD_U32(def + 40) - REX_LOAD_U32(def + 36)) / 244, count = REX_LOAD_U32(ribbon + 848);
    if (int32_t(known) < int32_t(n) || count - 1 > 4095) return false;
    for (uint32_t i = 0; i < n; ++i)
      for (uint32_t e = REX_LOAD_U32(layers + i * 88 + 4), z = REX_LOAD_U32(layers + i * 88 + 8); e < z; e += 184) {
        const uint32_t d = REX_LOAD_U32(e + 32), points = REX_LOAD_U32(d + 1588);
        if (REX_LOAD_U32(d + 1592) - points != count * 68) return false;
        each(ribbon, e, points, count);
      }
  }
  return true;
}
inline bool Lines(uint8_t* base, uint32_t relic) {
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/noquestlines.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  if (!On() || off) return false;
  LinesSeen& t = LinesOf(relic);
  uint32_t sign = 2166136261u;
  bool fresh = false;
  auto mix = [&](uint32_t v) { sign = (sign ^ v) * 16777619u; };
  const bool ok = LinesWalk(base, relic, [&](uint32_t ribbon, uint32_t e, uint32_t points, uint32_t count) {
    mix(ribbon), mix(e), mix(points), mix(count);
    fresh |= REX_LOAD_U32(ribbon + 852) < 24;  // how many updates old: a new ribbon could have an old one's place in memory
  });
  if (!ok || fresh || sign != t.sign) { t.sign = ok && !fresh ? sign : 0, ++t.whole; return false; }
  LinesWalk(base, relic, [&](uint32_t ribbon, uint32_t e, uint32_t points, uint32_t count) {
    REX_STORE_U32(e + 176, 0x3F800000u);
    const uint8_t* from = REX_RAW_ADDR(REX_LOAD_U32(ribbon + 784));
    for (uint32_t i = 0; i < count; ++i, from += 8)  // a point's first 4 bytes: its places over time (time, x, y); the first one is set
      if (const uint32_t place = REX_LOAD_U32(points + i * 68)) std::memcpy(REX_RAW_ADDR(place + 4), from, 8);
  });
  ++t.quick;
  static const bool check = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/questlinescheck.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  return !check;
}
// check: called after the game's own copy; every point's first place, size of its list and its other words against what Lines left
inline uint64_t LinesHash(uint8_t* base, uint32_t relic) {
  uint64_t h = 1469598103934665603ull;
  auto mix = [&](uint32_t v) { h = (h ^ v) * 1099511628211ull; };
  LinesWalk(base, relic, [&](uint32_t, uint32_t e, uint32_t points, uint32_t count) {
    mix(REX_LOAD_U32(e + 176));
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t o = points + i * 68, from = REX_LOAD_U32(o), to = REX_LOAD_U32(o + 4);
      mix(to - from);
      for (uint32_t a = from; a < to; a += 4) mix(REX_LOAD_U32(a));
      for (uint32_t a : {24u, 28u, 56u, 60u, 64u}) mix(REX_LOAD_U32(o + a));
    }
  });
  return h;
}

// one of the two lists of sparkles of a relic (sub_8296BF20): the relic's own two curves (size, strength) are worked out once, not once a sparkle.
// false: one of them is over, the game's loop takes it out of the list. Every 4th update, with a step as long as four (2026-12-20); a changed list at once
inline bool Sparkles(PPCContext& ctx, uint8_t* base, uint32_t list, uint32_t size, uint32_t strength) {
  if (!On()) return false;
  const PPCContext saved = ctx;
  auto value = [&](uint32_t curve) { ctx.r3.u64 = curve; ctx.lr = 0x8296C2ACu; sub_82420BD8(ctx, base); return ctx.f1.f64; };
  auto ld = [&](uint32_t a) { const uint64_t v = REX_LOAD_U64(a); double f; std::memcpy(&f, &v, 8); return f; };
  auto sd = [&](uint32_t a, double f) { uint64_t v; std::memcpy(&v, &f, 8); REX_STORE_U64(a, v); };
  const uint32_t from = REX_LOAD_U32(list), to = REX_LOAD_U32(list + 4);
  struct Seen { uint32_t list, from, to, newest, n; };
  static Seen seen[16];
  Seen* t = nullptr;
  for (Seen& x : seen) if (x.list == list) { t = &x; break; }
  if (!t) { static uint32_t next = 0; t = &seen[next++ & 15]; *t = Seen{list, 0, 0, 0, 0}; }
  const uint32_t newest = from != to ? REX_LOAD_U32(to - 4) : 0;
  const bool same = t->from == from && t->to == to && t->newest == newest;
  t->from = from, t->to = to, t->newest = newest;
  if (same && (++t->n & 3)) return true;
  const double step = same ? 4.0 : 1.0;
  for (uint32_t p = from; p != to; p += 4) {
    ctx.r3.u64 = REX_LOAD_U32(p) + 248;
    ctx.lr = 0x8296C230u;
    sub_8241E1F0(ctx, base);
    if ((ctx.r3.u32 & 255) && value(REX_LOAD_U32(p) + 248) == 0.0) { ctx = saved; return false; }
  }
  const double a = value(size), b = value(strength);
  for (uint32_t p = from; p != to; p += 4) {
    const uint32_t o = REX_LOAD_U32(p);
    sd(o + 496, a), sd(o + 544, b);
    const double v = value(o + 8) * step;
    sd(o + 488, ld(o + 488) + (REX_LOAD_U8(o + 528) ? -v : v));
  }
  ctx = saved;
  return true;
}

// the strip of sub_82968528, from its first quad. ribbon +0/+4 lengths, +784/+816 the two edges' points, +848 how many, +44 picture.
// seg, at: where the picture's start lies now; period: the picture's length along the line.
inline bool Ribbon(PPCContext& ctx, uint8_t* base, uint32_t ribbon, uint32_t g, uint32_t seg, double at, double period) {
  if (!On()) return false;
  auto lf = [&](uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; };
  auto be = [](float f) { uint32_t v; std::memcpy(&v, &f, 4); return __builtin_bswap32(v); };
  const uint32_t lengths = REX_LOAD_U32(ribbon), n = (REX_LOAD_U32(ribbon + 4) - lengths) >> 2, points = REX_LOAD_U32(ribbon + 848);
  const uint32_t a = REX_LOAD_U32(ribbon + 784), b = REX_LOAD_U32(ribbon + 816), image = REX_LOAD_U32(ribbon + 44);
  if (n == 0 || n > 4096 || points == 0 || points > 4096 || seg >= n || !(period > 0.0)) return false;
  constexpr uint32_t kAtOnce = 32, kQuad = 192;
  const double k = double(int32_t(REX_LOAD_U32(REX_LOAD_U32(0x82FB0000u + 9180) + 2160))) / 1200.0;
  const PPCContext saved = ctx;
  const uint32_t list = (saved.r1.u32 - 256 - kAtOnce * kQuad) & ~31u, frame = list - 256;
  uint32_t have = 0;
  auto send = [&] {
    if (!have) return;
    ctx = saved;
    REX_STORE_U32(frame, saved.r1.u32);
    ctx.r1.u64 = frame;
    ctx.r3.u64 = g, ctx.r4.u64 = image, ctx.r5.u64 = list, ctx.r6.u64 = have * 2;
    ctx.lr = 0x82968A7Cu;
    __imp__sub_8240C688(ctx, base);
    ctx = saved;
    have = 0;
  };
  const double start = at;
  double from = 0.0, along = 0.0;  // how far into the picture
  int32_t first = -1;
  for (uint32_t guard = 0; guard < 16384; ++guard) {
    const double len = lf(lengths + 4 * seg);
    double step = std::min(period - from, len - at);
    if (int32_t(seg) == first) {
      const double left = start - at;
      if (!(left < 0.0) && !(step < left)) step = left;
    }
    const uint32_t p0 = seg * 8, p1 = ((seg + 1) % points) * 8;
    const double t0 = at / len;
    at += step, along += step;
    const double t1 = at / len;
    const uint32_t u0 = be(float(from / period)), u1 = be(float(along / period)), one = be(1.0f);
    auto mix = [&](uint32_t e, uint32_t c, double t) { const float s = lf(e + p0 + c); return be(float(double(float((double(lf(e + p1 + c)) - s) * t + s)) * k)); };
    const uint32_t v[4][8] = {{mix(a, 0, t0), mix(a, 4, t0), 0, one, 0, 0, u0, one},
                              {mix(b, 0, t1), mix(b, 4, t1), 0, one, 0, 0, u1, 0},
                              {mix(b, 0, t0), mix(b, 4, t0), 0, one, 0, 0, u0, 0},
                              {mix(a, 0, t1), mix(a, 4, t1), 0, one, 0, 0, u1, one}};
    uint8_t* o = REX_RAW_ADDR(list + have * kQuad);
    for (int i : {0, 1, 2, 1, 0, 3}) std::memcpy(o, v[i], 32), o += 32;
    if (++have == kAtOnce) send();
    if (int32_t(seg) == first && start - at <= 0.0) break;
    if (!(at < len)) {
      if (first < 0) first = int32_t(seg);
      at = 0.0;
      seg = (seg + 1) % n;
    }
    if (!(along < period)) along = 0.0;
    from = along;
  }
  send();
  return true;
}
}  // namespace bejeweled3::quest
