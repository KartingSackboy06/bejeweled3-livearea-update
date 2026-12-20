// bejeweled3-vita (apply_vita_gemstill_native.py, 2026-12-18): native board "gem is still" test (update side, game
// logic: exact, same tests in the same order, same cv+64 writes by GetOutVal).
//   sub_82A161E0(board r3, gem r4): the gem rests on its cell and nothing holds it
//   sub_82A18E28(board r3): every gem on the 8x8 board is still and nothing else is going on
//   sub_82A18D40(board r3): the same, but gems of an active swap may move
// 82A18E28, 82A18D40 and 82A2A038 ask it for all 64 gems several times per update.
// Off: ux0:data/bejeweled3/nostill.txt. Check: ux0:data/bejeweled3/stillcheck.txt runs the recompiled 82A161E0 after
// the native one and compares the answers ("[stillcheck]" log line every 65536 calls).
#pragma once
#include <cstdio>
#include "bj3_curvedval_native.h"

REX_EXTERN(sub_82A0F148);
REX_EXTERN(sub_82A18D40);
REX_EXTERN(__imp__sub_82A161E0);
void Bj3GemStillCheckReport(uint64_t calls, uint64_t bad, uint32_t gem, uint32_t want, uint32_t got);  // frame_hooks

void Bj3GemMostStillReport(uint64_t calls, uint64_t yes, uint64_t bad, uint32_t want, uint32_t got);

namespace bejeweled3::gemstill {
inline int Mode() {  // 0 off, 1 on, 2 check
  static const int m = [] {
    if (FILE* f = std::fopen("ux0:data/bejeweled3/nostill.txt", "rb")) { std::fclose(f); return 0; }
    if (FILE* f = std::fopen("ux0:data/bejeweled3/stillcheck.txt", "rb")) { std::fclose(f); return 2; }
    return cv::Mode() == 0 ? 0 : 1;  // needs the native CurvedVal
  }();
  return m;
}

// sub_82A0F590(board, gem, 0): the gem is part of an active swap (board+3048..+3052, 272 bytes each)
inline bool InSwap(uint8_t* base, uint32_t board, uint32_t gem) {
  const uint32_t lo = REX_LOAD_U32(board + 3048);
  const int32_t n = int32_t(REX_LOAD_U32(board + 3052) - lo) / 272;
  for (int32_t i = 0; i < n; ++i) {
    const uint32_t s = lo + uint32_t(i) * 272u;
    if (REX_LOAD_U8(s + 264) != 0) continue;
    if (REX_LOAD_U32(s) == gem || REX_LOAD_U32(s + 4) == gem) return true;
  }
  return false;
}

// The curve of a resting gem: constant or linear over an empty input range (both ends 0), no linked curve, no source, no
// timer. Then GetInVal is +112 and GetOutVal is +16 (stored in +64), as cv::InVal and cv::OutVal would find out.
inline uint64_t s_quick = 0;
inline bool ConstantCurve(uint8_t* base, uint32_t cv) {
  return REX_LOAD_U32(cv + 4) < 2 && REX_LOAD_U32(cv) != 2 && (REX_LOAD_U32(cv + 48) | REX_LOAD_U32(cv + 52)) == 0 &&
         REX_LOAD_U8(cv + 101) == 0 && (REX_LOAD_U64(cv + 80) | REX_LOAD_U64(cv + 88)) == 0;
}

// sub_82A161E0
inline bool Still(PPCContext& ctx, uint8_t* base, uint32_t board, uint32_t gem) {
  const uint32_t curve = gem + 432;
  bool rests = false;
  if (ConstantCurve(base, curve)) {
    ++s_quick;
    const bool active = !(cv::D(base, curve + 112) == 0.0) && REX_LOAD_U32(curve + 4) != 0;
    if (!active && cv::F(base, gem + 28) == 0.0) {
      const uint64_t out = REX_LOAD_U64(curve + 16);
      if (REX_LOAD_U64(curve + 64) != out) REX_STORE_U64(curve + 64, out);
      if ((out << 1) == 0) rests = double(float(int32_t(REX_LOAD_U32(gem + 12) << 7))) == cv::F(base, gem + 20);
    }
  } else {
  // 8241E248: the curve still runs (its input is not at the end and it is not constant)
  const bool active = !(cv::InVal(ctx, base, curve) == cv::D(base, curve + 88)) && REX_LOAD_U32(curve + 4) != 0;
  if (!active && cv::F(base, gem + 28) == 0.0 && cv::OutVal(ctx, base, curve) == 0.0)
    rests = double(float(int32_t(REX_LOAD_U32(gem + 12) << 7))) == cv::F(base, gem + 20);
  }
  if (!rests && ((REX_LOAD_U32(gem + 584) & 0x80u) == 0 || REX_LOAD_U32(gem + 556) != 0xFFFFFFFFu)) return false;
  if (REX_LOAD_U32(gem + 36) == 6) return false;
  if (InSwap(base, board, gem)) return false;
  const uint32_t flags = REX_LOAD_U32(gem + 584);
  if (REX_LOAD_U8(gem + 406) == 0 && (flags & 0x10000u) == 0) return false;
  return REX_LOAD_U32(gem + 592) == 0 && (flags & 0x2000u) == 0;
}

inline bool StillChecked(PPCContext& ctx, uint8_t* base, uint32_t board, uint32_t gem) {
  if (Mode() != 2) return Still(ctx, base, board, gem);
  const uint32_t last = gem + 432 + 64;  // the curve's last value: both must leave the same
  const uint64_t last0 = REX_LOAD_U64(last);
  const bool got = Still(ctx, base, board, gem);
  const uint64_t last1 = REX_LOAD_U64(last);
  REX_STORE_U64(last, last0);
  static uint64_t calls = 0, bad = 0;
  bool want;
  {
    cv::GuestFrame g(ctx, base);
    ctx.r3.u64 = board; ctx.r4.u64 = gem;
    __imp__sub_82A161E0(ctx, base);
    want = (ctx.r3.u32 & 0xFF) != 0;
  }
  ++calls;
  const bool same_last = REX_LOAD_U64(last) == last1;
  if ((want != got || !same_last) && ++bad <= 4) Bj3GemStillCheckReport(calls, bad, gem, want, got + (same_last ? 0 : 2));
  if ((calls & 0xFFFF) == 0) Bj3GemStillCheckReport(calls, bad, 0, uint32_t(s_quick), 0);
  return want;
}

inline bool HookStill(PPCContext& ctx, uint8_t* base) {
  if (!Mode()) return false;
  ctx.r3.u64 = StillChecked(ctx, base, ctx.r3.u32, ctx.r4.u32) ? 1 : 0;
  return true;
}

// The gem two places on: the cache lines Still() reads.
inline void Prefetch(uint8_t* base, uint32_t board, uint32_t i) {
  if (i >= 62) return;
  if (const uint32_t next = REX_LOAD_U32(board + (53 + i) * 4)) {
    const uint8_t* at = reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(next));
    for (const uint32_t o : {0u, 36u, 406u, 436u, 480u, 512u, 544u, 584u}) __builtin_prefetch(at + o);
  }
}

// sub_82A18D40
inline bool MostStill(PPCContext& ctx, uint8_t* base, uint32_t board) {
  if (REX_LOAD_U32(board + 3552) != 0) return false;
  for (uint32_t i = 0; i < 64; ++i) {
    const uint32_t gem = REX_LOAD_U32(board + (51 + i) * 4);
    Prefetch(base, board, i);
    if (gem && !Still(ctx, base, board, gem) && !InSwap(base, board, gem)) return false;
  }
  cv::GuestFrame g(ctx, base);
  ctx.r3.u64 = board; ctx.lr = 0x82A18DECu;
  sub_82A0F148(ctx, base);
  if ((ctx.r3.u32 & 0xFF) != 0) return false;
  if (((REX_LOAD_U32(board + 4636) - REX_LOAD_U32(board + 4632)) & ~3u) != 0) return false;
  return REX_LOAD_U32(board + 10508) == 0;
}
inline bool HookMostStill(PPCContext& ctx, uint8_t* base) {
  static bool inside = false;
  if (inside || !Mode()) return false;
  const uint32_t board = ctx.r3.u32;
  const uint64_t lr0 = ctx.lr;
  const bool got = MostStill(ctx, base, board);
  if (Mode() == 2) {
    static uint64_t calls = 0, yes = 0, bad = 0;
    inside = true;
    ctx.r3.u64 = board;
    sub_82A18D40(ctx, base);
    inside = false;
    const bool want = (ctx.r3.u32 & 0xFF) != 0;
    ++calls;
    yes += want;
    if (want != got && ++bad <= 4) Bj3GemMostStillReport(calls, yes, bad, want, got);
    if (calls % 2000 == 0) Bj3GemMostStillReport(calls, yes, bad, 0, 0);
  }
  ctx.lr = lr0;
  ctx.r3.u64 = got ? 1 : 0;
  return true;
}

// sub_82A18E28
inline bool HookAllStill(PPCContext& ctx, uint8_t* base) {
  if (!Mode()) return false;
  const uint32_t board = ctx.r3.u32;
  ctx.r3.u64 = 0;
  if (REX_LOAD_U32(board + 3552) != 0) return true;
  for (uint32_t i = 0; i < 64; ++i) {
    const uint32_t gem = REX_LOAD_U32(board + (51 + i) * 4);
    Prefetch(base, board, i);
    if (gem && !StillChecked(ctx, base, board, gem)) { ctx.r3.u64 = 0; return true; }
  }
  cv::GuestFrame g(ctx, base);
  ctx.r3.u64 = board; ctx.lr = 0x82A18EB4u;
  sub_82A0F148(ctx, base);
  const bool busy = (ctx.r3.u32 & 0xFF) != 0;
  ctx.r3.u64 = 0;
  if (busy) return true;
  if (((REX_LOAD_U32(board + 4636) - REX_LOAD_U32(board + 4632)) & ~3u) != 0) return true;
  if (REX_LOAD_U8(board + 4432) == 0) {
    REX_STORE_U8(board + 4432, 1);
    ctx.r3.u64 = board; ctx.lr = 0x82A18F00u;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(board) + 576));
  }
  ctx.r3.u64 = 1;
  return true;
}
}  // namespace bejeweled3::gemstill
