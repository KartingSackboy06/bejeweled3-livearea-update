// bejeweled3-vita (apply_vita_bganim_lazy.py, 2026-12-19): the animated background's part tree is walked once per drawn frame.
// The animation's Update (sub_8242E3C8) works out the matrix and colour of every part (sub_824253C0) and clears the flag
// "parts are stale" (+2981). Its Draw (sub_8242E2C0) does the same walk itself when the flag is set. The game runs two
// updates per drawn frame, so one walk was never seen. Here the update only sets the flag. The two steps after the walk
// (sub_8242DE88, sub_8242E190) deal with particle effects hanging on parts; with such an effect in the tree everything stays
// as in the game.
// 2026-12-20: with effects in the tree (Ice Storm's tanks and columns, popups) the walk, the placing of the effects and their updates happen on every 3rd
// update (an animation frame lasts 3.3 updates, so none is missed), the effects advancing by the time that passed (g_bj3_fx_ticks). Off: nobganimfx.txt.
// Off: ux0:data/bejeweled3/nobganim.txt. Check: bganimcheck.txt: walks in the update as well, overwrites the results and walks
// again (the walk must not depend on them), and compares every part after the Draw's own walk. When the game has set
// the flag itself since the update (a jump or a restart of the animation) its Draw walks again as well: not compared.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <unordered_map>
#include <vector>

REX_EXTERN(sub_824253C0);
REX_EXTERN(sub_8242DE88);
REX_EXTERN(sub_8242E190);
extern uint32_t g_bj3_fx_ticks;   // updates an effect advances by when it is updated now
extern bool g_bj3_bganim_every;   // the caller keeps the time itself (Bejeweled3SkyDefer): run everything
void Bj3BgAnimReport(uint64_t updates, uint64_t lazy, uint64_t drawn, uint64_t bad, const char* what, uint32_t where, uint32_t want, uint32_t got);
void Bj3BgAnimMoved(uint64_t game, uint64_t same, uint64_t moved, double pixels, uint32_t colour);

namespace bejeweled3::bganim {
inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/nobganim.txt"); return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/bganimcheck.txt"); return on; }

// Part: +28 matrix (36 bytes), +64 colour (16 bytes), +80 / +84 children (120 bytes each, +4 the part), +100 / +104 effects.
inline bool HasEffects(uint8_t* base, uint32_t part) {
  if (int32_t((REX_LOAD_U32(part + 104) - REX_LOAD_U32(part + 100)) & ~63u) > 0) return true;
  for (uint32_t c = REX_LOAD_U32(part + 80), end = REX_LOAD_U32(part + 84); c < end; c += 120)
    if (const uint32_t p = REX_LOAD_U32(c + 4))
      if (HasEffects(base, p)) return true;
  return false;
}

struct Part { uint32_t at; uint8_t own[80]; };
using Parts = std::vector<Part>;
inline std::unordered_map<uint32_t, Parts> s_pending;  // per animation: its parts after the update, until it is drawn
inline uint64_t s_same = 0, s_moved = 0;  // drawings with the position of the update / with a later one
inline double s_pixels = 0;               // the largest differences in those
inline uint32_t s_colour = 0;
inline uint64_t s_game_walks = 0;         // drawings in which the game walks again itself
inline uint64_t s_updates = 0, s_lazy = 0, s_drawn = 0, s_bad = 0;
inline void Collect(uint8_t* base, uint32_t part, Parts& parts) {
  Part p;
  p.at = part;
  std::memcpy(p.own, REX_RAW_ADDR(part), 80);
  parts.push_back(p);
  for (uint32_t c = REX_LOAD_U32(part + 80), end = REX_LOAD_U32(part + 84); c < end; c += 120)
    if (const uint32_t q = REX_LOAD_U32(c + 4)) Collect(base, q, parts);
}
inline void Walk(PPCContext& ctx, uint8_t* base, uint32_t self) {
  ctx.r3.u64 = self; ctx.r4.u64 = REX_LOAD_U32(self + 396); ctx.r5.u64 = 0; ctx.r6.u64 = self + 2964; ctx.r7.u64 = 0;
  ctx.lr = 0x8242E474u;
  sub_824253C0(ctx, base);
}
inline void Compare(uint8_t* base, const Parts& parts, const char* what, bool overwritten, bool moved = false) {
  for (const Part& p : parts) {
    uint8_t* now = reinterpret_cast<uint8_t*>(REX_RAW_ADDR(p.at));
    if (overwritten) {  // a part the walk does not reach keeps the filling: put its old results back
      bool reached = false;
      for (uint32_t o = 28; o < 80; ++o) reached |= now[o] != 0x5A;
      if (!reached) { std::memcpy(now + 28, p.own + 28, 52); continue; }
    }
    for (uint32_t o = 0; o < 80; o += 4) {
      uint32_t want;
      std::memcpy(&want, p.own + o, 4);
      want = __builtin_bswap32(want);
      const uint32_t got = REX_LOAD_U32(p.at + o);
      if (want == got) continue;
      if (moved && o == 12) continue;
      if (moved && o >= 28 && o < 64) {  // matrix: pixels and scales
        float a, b;
        std::memcpy(&a, &want, 4);
        std::memcpy(&b, &got, 4);
        const double d = std::fabs(double(a) - double(b));
        if (d > s_pixels) s_pixels = d;
        if (d < 1.0) continue;
      }
      if (moved && o >= 64) {
        const uint32_t d = uint32_t(std::abs(int32_t(want) - int32_t(got)));
        if (d > s_colour) s_colour = d;
        if (d <= 8) continue;
      }
      if (++s_bad <= 30) Bj3BgAnimReport(s_updates, s_lazy, s_drawn, s_bad, what, o, want, got);
    }
  }
}

// In the update, instead of the walk and the two steps after it. true = left to the Draw.
inline bool Lazy(PPCContext& ctx, uint8_t* base, uint32_t self) {
  if (!On()) return false;
  ++s_updates;
  if (CheckOn() && s_updates % 2000 == 0) Bj3BgAnimReport(s_updates, s_lazy, s_drawn, s_bad, nullptr, 0, 0, 0), Bj3BgAnimMoved(s_game_walks, s_same, s_moved, s_pixels, s_colour);
  const uint32_t root = REX_LOAD_U32(self + 396);
  if (!root) { if (CheckOn()) s_pending.erase(self); return false; }
  if (HasEffects(base, root)) {
    if (CheckOn()) s_pending.erase(self);
    static const bool steps = !Exists("ux0:data/bejeweled3/nobganimfx.txt");
    if (!steps || CheckOn() || g_bj3_bganim_every || REX_LOAD_U8(self + 2986)) return false;
    struct Turn { uint32_t self, n; };  // s_steps_now
    static Turn table[64];
    Turn& t = table[(self * 2654435761u) >> 26];
    if (t.self != self) { t = {self, 0}; return false; }  // new here: at once, as the game
    if (++t.n < 3) { REX_STORE_U8(self + 2981, 1); return true; }
    const uint32_t ticks = t.n;
    t.n = 0;
    Walk(ctx, base, self);
    REX_STORE_U8(self + 2981, 0);
    g_bj3_fx_ticks = ticks;
    ctx.r3.u64 = self; ctx.r4.u64 = root; ctx.r5.u64 = 0; ctx.lr = 0x8242E494u;
    sub_8242DE88(ctx, base);
    g_bj3_fx_ticks = 1;
    ctx.r3.u64 = self; ctx.r4.u64 = root; ctx.r5.u64 = 0; ctx.lr = 0x8242E4A8u;
    sub_8242E190(ctx, base);
    return true;
  }
  ++s_lazy;
  if (CheckOn()) {
    Walk(ctx, base, self);
    Parts& parts = s_pending[self];
    parts.clear();
    Collect(base, root, parts);
    for (const Part& p : parts) std::memset(REX_RAW_ADDR(p.at + 28), 0x5A, 52);
    Walk(ctx, base, self);
    Compare(base, parts, "second walk", true);
    REX_STORE_U8(self + 2981, 0);  // as the game leaves it: Drawing() then sees whether the game would walk again itself
    return true;
  }
  REX_STORE_U8(self + 2981, 1);
  return true;
}
// In the Draw, before it looks at the flag (check mode): the game itself set it since the update (a jump or a restart of the
// animation) = its Draw walks as well, nothing to compare; otherwise let the Draw walk as it does without the check.
inline void Drawing(uint8_t* base, uint32_t self) {
  if (!CheckOn() || s_pending.find(self) == s_pending.end()) return;
  if (REX_LOAD_U8(self + 2981)) { ++s_game_walks; s_pending.erase(self); return; }
  REX_STORE_U8(self + 2981, 1);
}
// In the Draw, after its own walk.
inline void Drawn(uint8_t* base, uint32_t self) {
  if (!CheckOn()) return;
  const auto it = s_pending.find(self);
  if (it == s_pending.end()) return;
  ++s_drawn;
  bool moved = false;
  for (const Part& p : it->second) moved |= std::memcmp(p.own + 12, REX_RAW_ADDR(p.at + 12), 4) != 0;
  ++(moved ? s_moved : s_same);
  Compare(base, it->second, moved ? "drawing, position moved" : "drawing, same position", false, moved);
  s_pending.erase(it);
}
}  // namespace bejeweled3::bganim
