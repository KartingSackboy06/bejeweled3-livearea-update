// bejeweled3-vita (apply_vita_gemloops_native.py, 2026-12-19): the board update sub_82A3E778 walks the 64 gems five times on
// every update and nearly always finds nothing to do.
//  - Skip<kTimers>, <kCountdown>, <kScale>: at the top of an iteration, go past the gems whose fields show that the game's
//    code would do nothing (or only count +412 down, or write back the constant scale curve it already is). Every other
//    gem runs the game's code, in the game's order.
//  - Skip<kCurves>: the same in 82A40A50, whose loop steps six curves of every gem: a curve with a step of 0 does nothing.
//  - Skip<kPlain>: the gem updates 82993608 of 82A40A50: a plain gem (gemupd_native_block.h) whose two curves stand still only
//    gets a zero shake offset. With gemupdcheck.txt as well, the check compares with the game's own code.
//  - Tail: the last two loops (step the curve +272 and the counter +392; then the position from the curve +432 or the
//    speeds) only touch the gem itself: one pass. A curve that follows another one leaves both loops to the game.
// Off: ux0:data/bejeweled3/nogemloops.txt. Check: gemloopcheck.txt works out every result, lets the game's code run and
// compares all bytes of the gems.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "bj3_curvedval_native.h"
#include "bj3_gemupd_native.h"

REX_EXTERN(sub_82420D80);
void Bj3GemLoopsReport(const char* what, uint64_t gems, uint64_t quiet, uint64_t tails, uint64_t moving, uint64_t bad, uint32_t where,
                       uint32_t want, uint32_t got);

namespace bejeweled3::gemloops {
enum Kind { kTimers, kCountdown, kScale, kCurves, kPlain };
constexpr uint32_t kGemBytes = 1680, kConstants = 0x82277660u;
constexpr uint64_t kOne64 = 0x3FF0000000000000ull;

inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/nogemloops.txt"); return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/gemloopcheck.txt"); return on; }
inline uint8_t* Raw(uint8_t* base, uint32_t a) { return reinterpret_cast<uint8_t*>(REX_RAW_ADDR(a)); }
inline bool Zero64(uint8_t* base, uint32_t a) { return (REX_LOAD_U32(a) << 1 | REX_LOAD_U32(a + 4)) == 0; }  // 0.0 or -0.0

inline uint64_t s_gems = 0, s_quiet = 0, s_tails = 0, s_moving = 0, s_bad = 0;

// The scale curve (gem + 32) as 8241DDC0 (constant 1.0) leaves it and not stepping: the game reads 1.0 and sets it again.
inline bool ScaleQuiet(uint8_t* base, uint32_t cv) {
  return Zero64(base, cv + 8) && REX_LOAD_U32(cv + 4) == 1 && REX_LOAD_U32(cv) == 0 && REX_LOAD_U32(cv + 52) == 0 &&
         REX_LOAD_U32(cv + 48) == 0 && REX_LOAD_U8(cv + 99) == 0 && REX_LOAD_U64(cv + 16) == kOne64 &&
         REX_LOAD_U64(cv + 24) == kOne64 && REX_LOAD_U64(cv + 80) == 0 && REX_LOAD_U64(cv + 88) == 0 &&
         REX_LOAD_U64(cv + 112) == 0;
}
template <Kind K>
inline bool Quiet(uint8_t* base, uint32_t gem) {
  if constexpr (K == kTimers) {
    return (REX_LOAD_U32(gem + 584) & 0x160u) == 0 && (REX_LOAD_U32(gem + 656) << 1) == 0;
  } else if constexpr (K == kCountdown) {
    return int32_t(REX_LOAD_U32(gem + 592)) <= 0;
  } else if constexpr (K == kCurves) {
    return Zero64(base, gem + 432 + 8) && Zero64(base, gem + 152 + 8) && Zero64(base, gem + 672 + 8) &&
           Zero64(base, gem + 792 + 8) && Zero64(base, gem + 912 + 8) && Zero64(base, gem + 1032 + 8);
  } else if constexpr (K == kPlain) {
    return gemupd::Plain(base, gem) && Zero64(base, gem + 1408 + 8) && Zero64(base, gem + 1288 + 8);
  } else {
    return ScaleQuiet(base, gem + 32);
  }
}
template <Kind K>
inline void Apply(uint8_t* base, uint32_t gem) {
  if constexpr (K == kTimers) {
    const uint32_t t = REX_LOAD_U32(gem + 412);
    if (t) REX_STORE_U32(gem + 412, t - 1);
  } else if constexpr (K == kPlain) {
    REX_STORE_U32(gem + 636, 0);
    REX_STORE_U32(gem + 632, 0);
  } else if constexpr (K == kScale) {
    if (REX_LOAD_U64(gem + 96) != kOne64) REX_STORE_U64(gem + 96, kOne64);  // the curve's last value
  }
}

// The cache lines (32 bytes on the Vita) that Quiet reads.
template <Kind K>
inline void Prefetch(const uint8_t* gem) {
  if constexpr (K == kCurves) {
    for (const uint32_t o : {160u, 440u, 680u, 800u, 920u, 1040u}) __builtin_prefetch(gem + o);
  } else if constexpr (K == kPlain) {
    for (const uint32_t o : {0u, 584u, 636u, 1296u, 1416u, 1660u}) __builtin_prefetch(gem + o);
  } else {
    __builtin_prefetch(gem + (K == kScale ? 32 : 584));
  }
}

// Check mode: what the game's code should leave in a gem.
struct Pending { uint32_t gem = 0; const char* what = nullptr; uint8_t bytes[kGemBytes]; };
inline Pending s_pending;
inline void Compare(uint8_t* base, uint32_t gem, const uint8_t* mine, const char* what) {
  const uint8_t* at = Raw(base, gem);
  if (std::memcmp(at, mine, kGemBytes) == 0) return;
  for (uint32_t o = 0; o < kGemBytes; o += 4) {
    uint32_t m;
    std::memcpy(&m, mine + o, 4);
    m = __builtin_bswap32(m);
    if (m != REX_LOAD_U32(gem + o) && ++s_bad <= 30)
      Bj3GemLoopsReport(what, s_gems, s_quiet, s_tails, s_moving, s_bad, o, REX_LOAD_U32(gem + o), m);
  }
}

// The column to go on with: board r28, row offset (51 + 8 * row), column 0-8.
template <Kind K>
inline int64_t Skip(uint8_t* base, uint32_t board, uint32_t row, int64_t column) {
  if (!On()) return column;
  if constexpr (K == kPlain) {
    if (!gemupd::On() || (gemupd::CheckOn() && !CheckOn())) return column;
  }
  if (CheckOn()) {
    if (s_pending.gem) {
      Compare(base, s_pending.gem, s_pending.bytes, s_pending.what);
      s_pending.gem = 0;
    }
    if (column >= 8) return column;
    const uint32_t gem = REX_LOAD_U32(board + 4 * (row + uint32_t(column)));
    if (!gem) return column;
    if (++s_gems % 500000 == 0) Bj3GemLoopsReport(nullptr, s_gems, s_quiet, s_tails, s_moving, s_bad, 0, 0, 0);
    if (!Quiet<K>(base, gem)) return column;
    ++s_quiet;
    uint8_t before[kGemBytes];
    uint8_t* at = Raw(base, gem);
    std::memcpy(before, at, kGemBytes);
    Apply<K>(base, gem);
    std::memcpy(s_pending.bytes, at, kGemBytes);
    std::memcpy(at, before, kGemBytes);
    s_pending.gem = gem;
    s_pending.what = K == kTimers ? "timers" : K == kCountdown ? "countdown" : K == kScale ? "scale" : K == kCurves ? "six curves" : "plain gem";
    return column;
  }
  for (; column < 8; ++column) {
    const uint32_t at = board + 4 * (row + uint32_t(column));
    if (const uint32_t next = REX_LOAD_U32(at + 8)) Prefetch<K>(Raw(base, next));
    const uint32_t gem = REX_LOAD_U32(at);
    if (!gem) continue;
    if (!Quiet<K>(base, gem)) break;
    Apply<K>(base, gem);
  }
  return column;
}

// The caller keeps copies of the volatile registers and writes back only those it changed.
struct KeepRegisters {
  PPCContext& c;
  PPCRegister r[11], f[14];
  uint64_t lr;
  explicit KeepRegisters(PPCContext& ctx) : c(ctx), lr(ctx.lr) {
    PPCRegister* const rs[11] = {&c.r0, &c.r3, &c.r4, &c.r5, &c.r6, &c.r7, &c.r8, &c.r9, &c.r10, &c.r11, &c.r12};
    PPCRegister* const fs[14] = {&c.f0, &c.f1, &c.f2, &c.f3, &c.f4, &c.f5, &c.f6, &c.f7, &c.f8, &c.f9, &c.f10, &c.f11, &c.f12, &c.f13};
    for (int i = 0; i < 11; ++i) r[i] = *rs[i];
    for (int i = 0; i < 14; ++i) f[i] = *fs[i];
  }
  ~KeepRegisters() {
    PPCRegister* const rs[11] = {&c.r0, &c.r3, &c.r4, &c.r5, &c.r6, &c.r7, &c.r8, &c.r9, &c.r10, &c.r11, &c.r12};
    PPCRegister* const fs[14] = {&c.f0, &c.f1, &c.f2, &c.f3, &c.f4, &c.f5, &c.f6, &c.f7, &c.f8, &c.f9, &c.f10, &c.f11, &c.f12, &c.f13};
    for (int i = 0; i < 11; ++i) *rs[i] = r[i];
    for (int i = 0; i < 14; ++i) *fs[i] = f[i];
    c.lr = lr;
  }
};

inline void StoreF(uint8_t* base, uint32_t a, double v) {
  const float f = float(v);
  uint32_t b;
  std::memcpy(&b, &f, 4);
  REX_STORE_U32(a, b);
}
inline double Shifted(uint32_t v) { return REX_CVT_I64_F64(int64_t(int32_t(v << 7))); }  // a cell as pixels

inline void TailGem(PPCContext& ctx, uint8_t* base, uint32_t gem, double step) {
  if (!Zero64(base, gem + 272 + 8)) {
    ctx.r3.u64 = gem + 272;
    sub_82420D80(ctx, base);
  }
  const double count = cv::F(base, gem + 392);
  if (count != 0.0 || REX_LOAD_U8(gem + 605) != 0) {
    const double next = double(float(count + step));
    StoreF(base, gem + 392, next < 1.0 ? next : 0.0);  // not a number: 0, as in the game
  }
  const uint32_t curve = gem + 432;
  const double v = cv::OutVal(ctx, base, curve);
  if (v == 0.0) {
    const double sy = REX_FADDS(cv::F(base, gem + 1656), cv::F(base, gem + 1652));
    const double x = REX_FADDS(cv::F(base, gem + 1648), cv::F(base, gem + 16));
    const double y0 = cv::F(base, gem + 20);
    if (CheckOn() && (sy != 0.0 || cv::F(base, gem + 1648) != 0.0)) ++s_moving;  // falling
    StoreF(base, gem + 1652, sy);
    StoreF(base, gem + 16, x);
    StoreF(base, gem + 20, REX_FADDS(sy, y0));
    return;
  }
  ++s_moving;
  const double rest = 1.0 - v;
  const double ax = rest * Shifted(REX_LOAD_U32(gem + 8)), ay = rest * Shifted(REX_LOAD_U32(gem + 12));
  StoreF(base, gem + 16, double(float(REX_FMA_EXACT(v, Shifted(REX_LOAD_U32(gem + 552)), ax))));
  StoreF(base, gem + 20, double(float(REX_FMA_EXACT(v, Shifted(REX_LOAD_U32(gem + 556)), ay))));
}

inline uint8_t* s_mine = nullptr;  // check mode: 64 gems
inline uint32_t s_mine_gems[64];
inline uint32_t s_mine_count = 0;

// Both loops. False: the game's loops run (always in check mode).
inline bool Tail(PPCContext& ctx, uint8_t* base, uint32_t board) {
  if (!On()) return false;
  uint32_t gems[64], n = 0;
  for (uint32_t i = 0; i < 64; ++i)
    if (const uint32_t gem = REX_LOAD_U32(board + 204 + 4 * i)) {
      __builtin_prefetch(Raw(base, gem + 272 + 48));
      __builtin_prefetch(Raw(base, gem + 432 + 48));
      gems[n++] = gem;
    }
  for (uint32_t i = 0; i < n; ++i)
    for (const uint32_t cv : {gems[i] + 272, gems[i] + 432})
      if (REX_LOAD_U32(cv + 48) || REX_LOAD_U32(cv + 52)) return false;
  const bool check = CheckOn();
  static uint8_t* before = nullptr;
  if (check) {
    if (!s_mine) { s_mine = new uint8_t[64 * kGemBytes]; before = new uint8_t[64 * kGemBytes]; }
    for (uint32_t i = 0; i < n; ++i) std::memcpy(before + i * kGemBytes, Raw(base, gems[i]), kGemBytes);
  }
  {
    KeepRegisters keep(ctx);
    const double step = cv::F(base, kConstants + 656);
    for (uint32_t i = 0; i < n; ++i) {
      if (i + 1 < n) {
        __builtin_prefetch(Raw(base, gems[i + 1] + 8));
        __builtin_prefetch(Raw(base, gems[i + 1] + 432));
        __builtin_prefetch(Raw(base, gems[i + 1] + 1648));
      }
      TailGem(ctx, base, gems[i], step);
    }
  }
  if (!check) return true;
  ++s_tails;
  for (uint32_t i = 0; i < n; ++i) {
    std::memcpy(s_mine + i * kGemBytes, Raw(base, gems[i]), kGemBytes);
    std::memcpy(Raw(base, gems[i]), before + i * kGemBytes, kGemBytes);
    s_mine_gems[i] = gems[i];
  }
  s_mine_count = n;
  return false;
}
inline void TailDone(uint8_t* base) {  // after the game's loops
  if (!s_mine_count) return;
  for (uint32_t i = 0; i < s_mine_count; ++i) Compare(base, s_mine_gems[i], s_mine + i * kGemBytes, "tail");
  s_mine_count = 0;
}
}  // namespace bejeweled3::gemloops
