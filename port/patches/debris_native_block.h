// bejeweled3-vita (apply_vita_debris_native.py, 2026-12-19): what a destroyed gem leaves behind: effects of kind 10 (flash),
// 11 (shards) and 14 (glints) in the board's effects managers; ~870 at once when a supernova gem goes off, ~160 for a flame gem.
// Since 2026-12-20 also kind 7: the smoke behind the pieces of a bomb gem (kind 12 leaves one puff per update): up to 1,341 at once in the Time Bomb quests.
// The game keeps making them as its own objects. Here a whole list is moved in one loop (its part of sub_829DC9A0) and drawn in one
// loop (its part of sub_829DF7D8): the first sprite of an image by the game's own call, which sets the device state, the others
// straight into the image's vertex batch. A list with anything unusual in it (an effect tied to a gem, one with a running curve,
// another class) is left to the game's code.
// Off: ux0:data/bejeweled3/nodebris.txt. Check: debrischeck.txt: moves a copy, lets the game move the real ones and compares every
// field; every seventh sprite is drawn by the game instead and its six corners are compared.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "bj3_blit_native.h"

REX_EXTERN(sub_823FE350);
REX_EXTERN(sub_829500E0);
REX_EXTERN(sub_829CB820);
REX_EXTERN(sub_8240BB58);
REX_EXTERN(sub_8243AD30);
REX_EXTERN(sub_8243AF58);
REX_EXTERN(sub_8243AFE8);
void Bj3DebrisReport(uint64_t moved, uint64_t left, uint64_t checked, uint64_t bad, uint64_t direct, uint64_t guest, uint64_t lists_left, const char* what, int kind, float want, float got);

namespace bejeweled3::debris {
using blit::LF;
using blit::SF;
inline uint64_t s_moved = 0, s_left = 0, s_checked = 0, s_bad = 0, s_direct = 0, s_guest = 0, s_lists_left = 0;

inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/nodebris.txt"); return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/debrischeck.txt"); return on; }
inline bool Mine(uint32_t list) { return list == 7 || list == 10 || list == 11 || list == 14; }
// moved here but drawn by the game: 18 (Diamond Mine's rock and gravel pieces, see bj3_rockfx_native.h; 2026-12-21)
inline bool Moved(uint32_t list) { return Mine(list) || list == 18; }
inline int32_t Trunc(double v) { return int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(v)))); }
inline void Report(const char* what = nullptr, int kind = 0, float want = 0, float got = 0) {
  Bj3DebrisReport(s_moved, s_left, s_checked, s_bad, s_direct, s_guest, s_lists_left, what, kind, want, got);
}
inline void Bad(const char* what, int kind, float want, float got) { if (++s_bad <= 12) Report(what, kind, want, got); }

// A curve that stands still: no step (82420D80), not running and not finished (8241E1F0).
inline bool CurveIdle(uint8_t* base, uint32_t c) {
  return ((REX_LOAD_U32(c + 8) & 0x7FFFFFFFu) | REX_LOAD_U32(c + 12)) == 0 && REX_LOAD_U8(c + 101) == 0 && REX_LOAD_U8(c + 99) == 0;
}

// The fields one update may change.
constexpr uint32_t kFields[] = {16, 20, 24, 28, 32, 36, 60, 64, 76, 80, 88, 92, 144, 424, 428};
struct Move { uint32_t v[std::size(kFields)]; uint8_t dead; };
inline std::vector<Move> s_expect;

inline bool Plain(uint8_t* base, uint32_t e) {
  return REX_LOAD_U32(e) == 0x8227C664u && CurveIdle(base, e + 160) && CurveIdle(base, e + 280);
}

// One effect, the updates first..last-1 (tick: the manager's counter in each of them). out: the result goes there instead (check mode).
struct Turn { uint32_t tick; uint32_t count; bool turn; };  // an update still to be done for the first `count` effects of the list
inline void Advance(uint8_t* base, uint32_t e, uint32_t list, const Turn* first, const Turn* last, Move* out) {
  const int32_t period = int32_t(REX_LOAD_U32(e + 408)), every = period ? period : 1;
  const float part = 1.0f / float(every);
  float x = LF(base, e + 16), y = LF(base, e + 20), z = LF(base, e + 24);
  float vx = LF(base, e + 28), vy = LF(base, e + 32), vz = LF(base, e + 36);
  float delay = LF(base, e + 64), alpha = LF(base, e + 76), dalpha = LF(base, e + 80), size = LF(base, e + 88), dsize = LF(base, e + 92);
  float spin = LF(base, e + 144), a = LF(base, e + 424), b = LF(base, e + 428);
  uint32_t cel = REX_LOAD_U32(e + 60);
  const uint32_t flags = REX_LOAD_U32(e + 444);
  uint8_t dead = REX_LOAD_U8(e + 448);
  const float e44 = LF(base, e + 44), e48 = LF(base, e + 48), e52 = LF(base, e + 52), e56 = LF(base, e + 56), e72 = LF(base, e + 72), e148 = LF(base, e + 148),
              e432 = LF(base, e + 432), e436 = LF(base, e + 436), least = LF(base, e + 104), largest = LF(base, e + 108), top = LF(base, e + 84);
  for (; first != last; ++first) {
    const uint32_t tick = first->tick;
    x = float(double(vx) * double(part) + double(x));
    y = float(double(vy) * double(part) + double(y));
    z = float(double(vz) * double(part) + double(z));
    if (every == 1 || int32_t(tick) % every == 0) {
      const float gravity = e56 + vy;
      vx = e44 * vx;
      vz = e52 * vz;
      vy = gravity * e48;
      if ((flags & 4) && delay > 0.0f) {
        delay -= 0.01f;
        if (!(delay > 0.0f)) delay = 0.0f;
      } else {
        alpha = dalpha + alpha;
        size = dsize + size;
      }
    }
    if (list == 10) {
      vy = e56 + vy;
      const float by = first->turn ? vy * 0.02f : 0.0f;
      size += 0.05f;
      spin = by + spin;
      if (size > 0.5f) size = 0.5f;
    } else if (list == 11) {
      if ((tick & 1) == 0) cel = uint32_t((int32_t(cel) + 1) % 40);
      vx *= e72;
      vy *= e72;
      spin = e148 + spin;
      a = e432 + a;
      b = e436 + b;
    } else if (list == 7) {
      vx *= 0.95f;
    } else if (list == 18) {  // 829DD358: slows down sideways, gone below the bottom line
      vx = e72 * vx;
      if (y > LF(base, 0x82277660u + 1444)) dead = 1;
    } else {
      const float old = vx;
      vx = e432 * vx;
      if (float(double(vy) * double(vy) + double(old * old)) > a * a) vy = e432 * vy;
      else dalpha = b;
      spin = e148 + spin;
      size = dsize + size;
    }
    if (size < least) {
      size = least;
      dead = 1;
    } else if (size > largest) {
      size = largest;
      if (flags & 1) dsize = -dsize;
    }
    if (alpha > top) {
      alpha = top;
      if (flags & 2) dalpha = -dalpha;
      else dead = 1;
    } else if (!(alpha > 0.0f)) {
      dead = 1;
    }
  }
  if (out) {
    const float f[] = {x, y, z, vx, vy, vz, 0, delay, alpha, dalpha, size, dsize, spin, a, b};
    for (size_t i = 0; i < std::size(kFields); ++i) std::memcpy(&out->v[i], &f[i], 4);
    out->v[6] = cel;
    out->dead = dead;
    return;
  }
  SF(base, e + 16, x); SF(base, e + 20, y); SF(base, e + 24, z); SF(base, e + 28, vx); SF(base, e + 32, vy); SF(base, e + 36, vz);
  REX_STORE_U32(e + 60, cel);
  SF(base, e + 64, delay); SF(base, e + 76, alpha); SF(base, e + 80, dalpha); SF(base, e + 88, size); SF(base, e + 92, dsize); SF(base, e + 144, spin);
  if (list == 11) { SF(base, e + 424, a); SF(base, e + 428, b); }
  if (dead) REX_STORE_U8(e + 448, 1);
}

// The updates are noted and done together, right before the list is drawn (or after kLate of them): the same steps on the same numbers, but the effects (464 bytes
// each, spread over the memory) are fetched once per picture instead of once per update. An effect made meanwhile stands at the end of the list and gets only the
// updates since then. When the game has taken dead ones out of the list, what is left of it counts as older than all noted updates. Off: nodebrislate.txt.
constexpr int kLate = 8;
struct Late { uint32_t manager = 0, list = 0, known = 0; int n = 0; Turn at[kLate]; };
inline Late s_late[32];
inline Late& LateOf(uint32_t manager, uint32_t list) {
  Late* spare = &s_late[0];
  for (Late& l : s_late) {
    if (l.manager == manager && l.list == list) return l;
    if (!l.n && (spare->n || !l.manager)) spare = &l;
  }
  static uint32_t turn = 0;
  if (spare->n) spare = &s_late[turn++ % 32];  // all taken by lists that no longer exist
  *spare = Late{};
  spare->manager = manager, spare->list = list;
  return *spare;
}
inline void Flush(uint8_t* base, Late& l, uint32_t lo, uint32_t hi) {
  if (!l.n) return;
  const uint32_t count = (hi - lo) / 4;
  for (uint32_t i = 0; i < count; ++i) {
    const uint32_t at = lo + 4 * i;
    if (hi - at > 8) {
      const uint8_t* n = reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(at + 8)));
      __builtin_prefetch(n, 1); __builtin_prefetch(n + 64, 1); __builtin_prefetch(n + 128, 1); __builtin_prefetch(n + 400, 1);
    }
    int from = 0;
    while (from < l.n && l.at[from].count <= i) ++from;
    if (from == l.n) break;  // the counts only grow: all that follow are newer still
    Advance(base, REX_LOAD_U32(at), l.list, l.at + from, l.at + l.n, nullptr);
  }
  l.n = 0;
}

// true: every effect of the list is moved
inline bool Step(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t list) {
  if (!Moved(list) || !On()) return false;
  static const bool late = !Exists("ux0:data/bejeweled3/nodebrislate.txt") && !CheckOn();
  const uint32_t lo = REX_LOAD_U32(manager + 164 + 16 * list), hi = REX_LOAD_U32(manager + 168 + 16 * list), count = (hi - lo) / 4;
  Late& l = LateOf(manager, list);
  const uint32_t tick = REX_LOAD_U32(manager + 584);
  if (lo == hi) { l.n = 0; l.known = 0; return true; }
  if (l.n && tick != l.at[l.n - 1].tick + 1) l.n = 0, l.known = 0;  // another manager in the same place
  if (count < l.known || tick % 24 == list) {  // dead ones were (or may have been) taken out
    for (int i = 0; i < l.n; ++i) l.at[i].count = std::min(l.at[i].count, count);
    l.known = 0;
  }
  s_expect.clear();
  for (uint32_t at = lo + 4 * (late ? l.known : 0); at != hi; at += 4)
    if (!Plain(base, REX_LOAD_U32(at))) { Flush(base, l, lo, hi); l.known = 0; s_left += count; ++s_lists_left; return false; }
  l.known = count;
  bool turn = false;
  if (list == 10) {
    const PPCContext saved = ctx;
    ctx.r3.u64 = REX_LOAD_U32(0x82FB23DCu); ctx.lr = 0x829DD1ACu;
    sub_823FE350(ctx, base);
    turn = (ctx.r3.u32 & 0xFF) != 0;
    ctx = saved;
  }
  l.at[l.n++] = {tick, count, turn};
  s_moved += count;
  if (CheckOn()) {
    for (uint32_t at = lo; at != hi; at += 4) {
      s_expect.emplace_back();
      Advance(base, REX_LOAD_U32(at), list, l.at, l.at + 1, &s_expect.back());
    }
    l.n = 0;
    return false;
  }
  if (!late || l.n == kLate) Flush(base, l, lo, hi);
  return true;
}

// check mode: the game has moved the list now
inline void StepDone(uint8_t* base, uint32_t manager, uint32_t list) {
  if (s_expect.empty() || !Moved(list)) return;
  const uint32_t lo = REX_LOAD_U32(manager + 164 + 16 * list), n = (REX_LOAD_U32(manager + 168 + 16 * list) - lo) / 4;
  for (uint32_t k = 0; k < n && k < s_expect.size(); ++k) {  // the game may add glints to another list meanwhile, never to this one's start
    const uint32_t e = REX_LOAD_U32(lo + 4 * k);
    const Move& m = s_expect[k];
    ++s_checked;
    for (size_t i = 0; i < std::size(kFields); ++i) {
      const uint32_t want = REX_LOAD_U32(e + kFields[i]);
      if (want == m.v[i]) continue;
      static char name[16];
      std::snprintf(name, sizeof name, "+%u", kFields[i]);
      float w, g;
      std::memcpy(&w, &want, 4); std::memcpy(&g, &m.v[i], 4);
      Bad(name, int(list), w, g);
      break;
    }
    if ((REX_LOAD_U8(e + 448) != 0) != (m.dead != 0)) Bad("dead", int(list), REX_LOAD_U8(e + 448), m.dead);
  }
  if (n < s_expect.size()) Bad("count", int(list), float(n), float(s_expect.size()));
  s_expect.clear();
  static uint64_t next = 50000;  // check mode only: proof that the comparisons run (the draw's report needs native drawing)
  if (s_checked >= next) { next += 50000; Report(); }
}

inline void SinCos(float a, float* s, float* c) {  // error below 1e-6 for the angles the effects use
  if (!(std::fabs(a) < 8192.0f)) { *s = std::sin(a); *c = std::cos(a); return; }
  const float q = a * 0.636619772f;
  const int32_t n = int32_t(q + (q >= 0 ? 0.5f : -0.5f));
  const float fn = float(n), r = ((a - fn * 1.5703125f) - fn * 4.837512969970703125e-4f) - fn * 7.549789948768648e-8f, z = r * r;
  const float sr = ((-1.9515295891e-4f * z + 8.3321608736e-3f) * z - 1.6666654611e-1f) * z * r + r;
  const float cr = ((2.443315711809948e-5f * z - 1.388731625493765e-3f) * z + 4.166664568298827e-2f) * z * z - 0.5f * z + 1.0f;
  switch (n & 3) {
    case 0: *s = sr; *c = cr; break;
    case 1: *s = cr; *c = -sr; break;
    case 2: *s = -sr; *c = -cr; break;
    default: *s = -cr; *c = sr; break;
  }
}

// true: the whole list is drawn
inline bool Draw(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t g, uint32_t layer, uint32_t list) {
  if (!Moved(list) || !On()) return false;
  const uint32_t lo = REX_LOAD_U32(manager + 164 + 16 * list), hi = REX_LOAD_U32(manager + 168 + 16 * list);
  if (Late& l = LateOf(manager, list); l.n) Flush(base, l, lo, hi);
  if (!Mine(list)) return false;  // moved here, drawn by the game
  if (!blit::NativeOn() || blit::g_capture) return false;
  if (lo == hi) return true;
  layer &= 0xFF;
  const uint32_t board = REX_LOAD_U32(manager + 160), helper = REX_LOAD_U32(0x82FB23F4u);
  if ((board && LF(base, board + 4728) != 0.0f) || REX_LOAD_U8(helper + 8) != 0) return false;
  for (uint32_t at = lo; at != hi; at += 4) {
    const uint32_t e = REX_LOAD_U32(at);
    if (REX_LOAD_U32(e + 40) != 0 || REX_LOAD_U32(e) != 0x8227C664u) return false;
  }
  const PPCContext saved = ctx;
  const uint32_t F = ctx.r1.u32 - 768;  // +80..+127 tile lookup, +128 colour, +176 source rectangle, +256 a Transform, +384 vertices
  REX_STORE_U32(F, ctx.r1.u32);
  ctx.r1.u32 = F;
  const uint32_t dst = REX_LOAD_U32(g + 112), clip = g + 32, dev = REX_LOAD_U32(dst + 116);
  const float k = float(int32_t(REX_LOAD_U32(REX_LOAD_U32(0x82FB23DCu) + 2160))), unit = LF(base, 0x82277660u + 364);  // 1/1200
  const float visible = LF(base, manager + 580);
  const int32_t cx = int32_t(REX_LOAD_U32(clip)), cy = int32_t(REX_LOAD_U32(clip + 4));
  const int32_t cw = int32_t(REX_LOAD_U32(clip + 8)), ch = int32_t(REX_LOAD_U32(clip + 12));
  const bool clip_all = cx == 0 && cy == 0 && cw == int32_t(REX_LOAD_U32(dst + 56)) && ch == int32_t(REX_LOAD_U32(dst + 60));
  const float cl = float(cx), cr = float(cx + cw), ct = float(cy), cb = float(cy + ch), gx = LF(base, g + 8), gy = LF(base, g + 12);
  const uint32_t stk1 = REX_LOAD_U32(g + 52);
  const bool pushed = int32_t(stk1 - REX_LOAD_U32(g + 48)) >> 4 != 0;
  int32_t top[4] = {};
  if (pushed) for (int i = 0; i < 4; ++i) top[i] = int32_t(REX_LOAD_U32(stk1 - 16 + 4 * i));
  REX_STORE_U32(g + 100, list == 10 ? 1u : 0u);  // additive or not
  REX_STORE_U8(g + 104, 1);                      // with a colour
  struct Cel { uint8_t state; float hw, hh; uint32_t uv[8]; };
  static Cel cels[64];  // main thread only
  uint32_t img_ready = 0, img_known = 0, tex = 0, src = 0;
  int32_t own[4] = {255, 255, 255, 255};
  bool any = false;
  auto commit = [&]() {
    for (int i = 0; i < 4; ++i) REX_STORE_U32(F + 128 + 4 * i, uint32_t(own[i]));
    ctx.r3.u64 = g; ctx.r4.u64 = F + 128; ctx.lr = 0x829E0060u;
    sub_8240BB58(ctx, base);
  };
  for (uint32_t at = lo; at != hi; at += 4) {
    const uint32_t e = REX_LOAD_U32(at);
    if (hi - at > 8) {
      const uint8_t* n = reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(at + 8)));
      __builtin_prefetch(n); __builtin_prefetch(n + 64); __builtin_prefetch(n + 128); __builtin_prefetch(n + 400);
    }
    if (REX_LOAD_U8(e + 12) != layer || REX_LOAD_U8(e + 448) != 0) continue;
    any = true;
    const float life = LF(base, e + 76), size = LF(base, e + 88), rot = LF(base, e + 144);
    const float f30 = visible * (life > 1.0f ? 1.0f : life);
    uint32_t img;
    float sx, sy, u = 1.0f;
    int32_t rc[4];
    float x = (LF(base, e + 16) * k) * unit, y = (LF(base, e + 20) * k) * unit;
    uint32_t idx = 0;
    if (list == 10) {
      img = REX_LOAD_U32(0x82FADFA8u);
      own[3] = Trunc(f30 * 255.0f);
      sx = sy = size * f30;
      rc[0] = rc[1] = 0; rc[2] = int32_t(REX_LOAD_U32(img + 44)); rc[3] = int32_t(REX_LOAD_U32(img + 48));
    } else {
      for (int i = 0; i < 3; ++i) own[i] = int32_t(REX_LOAD_U32(e + 112 + 4 * i));
      if (list == 14 || list == 7) {
        img = REX_LOAD_U32(e + 400);
        idx = REX_LOAD_U32(e + 60);
        own[3] = Trunc(f30 * 255.0f);
        sx = sy = size;
      } else {
        img = REX_LOAD_U32(0x82FAD50Cu);
        const int64_t spin = int64_t(int32_t(e)) * int64_t(int32_t(REX_LOAD_U32(manager + 584)));
        idx = uint32_t(int32_t(spin - spin / 8 * 8));
        float f28 = life * visible;
        if (f28 > 0.0f) f28 = std::sqrt(f28);
        own[3] = Trunc(f28 * 255.0f);
        auto tilt = [](float angle) {
          float s, c;
          SinCos(angle, &s, &c);
          return c > 0.0f ? (c < 0.25f ? 0.25f : c) : c < 0.0f ? (c > -0.25f ? -0.25f : c) : c;
        };
        sx = (tilt(LF(base, e + 424)) * size) * 1.4f;
        sy = (tilt(LF(base, e + 428)) * size) * 1.4f;
        u = size * 1.15f;
        x = float(Trunc(x)); y = float(Trunc(y));
      }
      const int32_t cols = int32_t(REX_LOAD_U32(img + 56)), rows = int32_t(REX_LOAD_U32(img + 52));
      rc[2] = int32_t(REX_LOAD_U32(img + 44)) / cols; rc[3] = int32_t(REX_LOAD_U32(img + 48)) / rows;
      rc[0] = (list == 11 ? int32_t(idx) : int32_t(idx) % cols) * rc[2];
      rc[1] = list == 11 ? 0 : int32_t(idx) / cols * rc[3];
    }
    auto by_game = [&]() {
      const uint32_t R = F + 176, T = F + 256;
      for (int i = 0; i < 4; ++i) REX_STORE_U32(R + 4 * i, uint32_t(rc[i]));
      if (list != 11) {
        ctx.r3.u64 = g; ctx.r4.u64 = img; ctx.r5.u64 = R;
        ctx.f1.f64 = x; ctx.f2.f64 = y; ctx.f3.f64 = rot; ctx.f4.f64 = sx; ctx.f5.f64 = sy; ctx.lr = 0x829E00E8u;
        sub_829500E0(ctx, base);
        return;
      }
      ctx.r3.u64 = T; ctx.lr = 0x829DFCC8u;
      sub_8243AD30(ctx, base);
      ctx.r3.u64 = T; ctx.f1.f64 = rot; ctx.lr = 0x829DFCD4u;
      sub_8243AF58(ctx, base);
      ctx.r3.u64 = T; ctx.f1.f64 = sx; ctx.f2.f64 = sy; ctx.lr = 0x829DFD70u;
      sub_8243AFE8(ctx, base);
      ctx.r3.u64 = T; ctx.f1.f64 = u; ctx.f2.f64 = u; ctx.lr = 0x829DFDA0u;
      sub_8243AFE8(ctx, base);
      ctx.r3.u64 = helper; ctx.r4.u64 = g; ctx.r5.u64 = img; ctx.r6.u64 = T; ctx.r7.u64 = R; ctx.r10.u64 = 0;
      ctx.f1.f64 = x; ctx.f2.f64 = y; ctx.lr = 0x829DFEA8u;
      sub_829CB820(ctx, base);
    };
    const bool usual = list == 11 || (rot != 0.0f && sx != 1.0f);  // the others take the game's own path, with another filter
    if (usual && img == img_ready && idx < 64) {
      Cel& c = cels[idx];
      if (c.state == 0) {
        c.state = 2;
        if (rc[2] > 0 && rc[3] > 0) {
          REX_STORE_U32(F + 96, uint32_t(rc[2])); REX_STORE_U32(F + 100, uint32_t(rc[3]));
          blit::TileLookup(ctx, base, src, img, rc[0], rc[1], F);
          if (ctx.r3.u32 == tex && int32_t(REX_LOAD_U32(F + 96)) == rc[2] && int32_t(REX_LOAD_U32(F + 100)) == rc[3]) {
            const uint32_t u0 = REX_LOAD_U32(F + 120), u1 = REX_LOAD_U32(F + 112), v0 = REX_LOAD_U32(F + 116), v1 = REX_LOAD_U32(F + 104);
            const uint32_t U[4] = {u0, u1, u0, u1}, V[4] = {v0, v0, v1, v1}, Q = F + 384;
            for (int i = 0; i < 4; ++i) { REX_STORE_U32(Q + 32 * i + 24, U[i]); REX_STORE_U32(Q + 32 * i + 28, V[i]); }
            blit::UvApply(base, dev, Q);
            for (int i = 0; i < 4; ++i) std::memcpy(c.uv + 2 * i, REX_RAW_ADDR(Q + 32 * i + 24), 8);
            c.hw = float(rc[2]) * 0.5f; c.hh = float(rc[3]) * 0.5f;
            c.state = 1;
          }
        }
      }
      if (c.state == 1) {
        float sn, cs;
        SinCos(rot, &sn, &cs);
        const float ax = sx * u, ay = sy * u;
        const float A = ax * cs * c.hw, B = ax * sn * c.hh, C = -ay * sn * c.hw, D = ay * cs * c.hh, ox = x + gx, oy = y + gy;
        const float X[4] = {ox - A - B, ox + A - B, ox - A + B, ox + A + B}, Y[4] = {oy - C - D, oy + C - D, oy - C + D, oy + C + D};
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
          int32_t out[4];
          for (int i = 0; i < 4; ++i) {
            out[i] = own[i];
            if (pushed) { const int32_t v = int32_t(uint32_t(own[i]) * uint32_t(top[i])) / 255; out[i] = v > 255 ? 255 : v; }
          }
          const uint32_t col = (uint32_t(out[3]) << 24) | ((uint32_t(out[0]) & 0xFF) << 16) | ((uint32_t(out[1]) & 0xFF) << 8) | (uint32_t(out[2]) & 0xFF);
          uint8_t* const to = reinterpret_cast<uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(dst + 84) + 32 * n));
          blit::PutQuad(to, X, Y, z, 1.0f, col, c.uv);
          ++s_direct;
          if (CheckOn() && s_direct % 7 == 0 && n + 18 < REX_LOAD_U32(dst + 92)) {  // the game draws it instead: the same six corners?
            uint8_t mine[192];
            std::memcpy(mine, to, 192);
            std::memset(to, 0, 192);
            commit();
            by_game();
            ++s_checked;
            if (REX_LOAD_U32(dst + 88) != n + 6) Bad("corners: count", int(list), float(REX_LOAD_U32(dst + 88)), float(n + 6));
            else
              for (uint32_t i = 0; i < 48; ++i) {
                uint32_t a, b;
                std::memcpy(&a, to + 4 * i, 4); std::memcpy(&b, mine + 4 * i, 4);
                a = __builtin_bswap32(a); b = __builtin_bswap32(b);
                if (a == b) continue;
                float w, o;
                std::memcpy(&w, &a, 4); std::memcpy(&o, &b, 4);
                if (i % 8 < 2 && std::fabs(w - o) < 0.01f) continue;  // the sine is a float here: a hundredth of a pixel
                Bad(i % 8 == 4 ? "corner colour" : i % 8 < 4 ? "corner place" : "corner picture", int(list), w, o);
                break;
              }
            continue;
          }
          REX_STORE_U32(dst + 88, n + 6);
          if (n + 9 > REX_LOAD_U32(dst + 92)) {
            ctx.r3.u64 = dst; ctx.lr = 0x82565908u;
            REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
          }
          continue;
        }
      }
    }
    commit();
    by_game();
    ++s_guest;
    uint32_t data = 0;
    const bool ok = usual && REX_LOAD_U32(g + 112) == dst && REX_LOAD_U32(REX_LOAD_U32(dst) + 332) == 0x8255F178u && REX_LOAD_U32(dst + 40) == 32 &&
                    REX_LOAD_U32(dst + 92) >= 9 && REX_LOAD_U32(dst + 68) == REX_LOAD_U32(dst + 72) && blit::FastData(base, dst, img, &data);
    img_ready = ok ? img : 0;
    if (ok) {
      const uint32_t bound = blit::BoundTex(base, dev), from = REX_LOAD_U32(data + 8);
      if (img != img_known || bound != tex || from != src) {
        img_known = img; tex = bound; src = from;
        for (Cel& c : cels) c.state = 0;
      }
    }
  }
  if (any) commit();
  ctx = saved;
  static uint32_t frames = 0;
  if (++frames % 600 == 0) Report();
  return true;
}
}  // namespace bejeweled3::debris
