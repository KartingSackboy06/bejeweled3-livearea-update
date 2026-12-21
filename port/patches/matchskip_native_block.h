// bejeweled3-vita (apply_vita_matchskip_native.py, 2026-12-19): the board's search for matches, sub_82A2A038 (board r3, flag r4,
// gems r5 and r6) -> r3. It runs on every update, also with nothing moving: seven trees on the heap, every cell twice.
// It walks the 8 x 8 cells along both directions and acts only on a run of three or more gems of one colour that also pass its
// other tests (settled, not locked, not swapping, ...). Here the colours alone are scanned first. Without three equal
// neighbours no run can pass the full tests either: everything after the scan works on empty lists and the answer is 0.
// Game logic: any possible run goes to the game's own code, unchanged.
// 2026-12-21: the search also counts a gem only if it passes its per-gem test (82A2A3C4..82A2A42C: type +36 not 6, not in a
// pending swap, +406 set, +592 zero, curve +432 at 0.0, no 0x2000 in +584). Gems in colour triples get that test too (in
// the search's order, each at most once); a gem that fails counts as no colour. Falling, locked and swapping gems no longer
// make the search run.
// Off: ux0:data/bejeweled3/nomatchskip.txt. Check: matchcheck.txt runs the game's code anyway; its answer has to be 0, and the
// board and its gems have to stay the same (the last curve value noted in a gem, 432 + 64, may change: it is worked out again
// before every use).
#pragma once
#include <cstdio>
#include <cstring>
#include <vector>
#include "bj3_curvedval_native.h"

REX_EXTERN(sub_82A2A038);
REX_EXTERN(sub_82420BD8);
void Bj3MatchSkipReport(uint64_t calls, uint64_t skipped, uint64_t by_state, uint64_t bad, const char* what, uint32_t where,
                        uint32_t want, uint32_t got);

namespace bejeweled3::matchskip {
inline bool Exists(const char* path) {
  if (std::FILE* f = std::fopen(path, "rb")) { std::fclose(f); return true; }
  return false;
}
inline bool On() {
  static const bool on = !Exists("ux0:data/bejeweled3/nomatchskip.txt");
  return on;
}
inline bool CheckOn() {
  static const bool on = Exists("ux0:data/bejeweled3/matchcheck.txt");
  return on;
}

constexpr uint32_t kCells = 204;  // board: 64 gem pointers, row by row

inline uint64_t s_calls = 0, s_skipped = 0, s_by_state = 0, s_bad = 0;

// sub_82A0F590(board, gem, 1), read-only: the gem is in a pending swap (board+3048..+3052, 272 bytes each; with flag 1 only
// entries with +256 set and +260 zero count, +264 set never).
inline bool InSwap(uint8_t* base, uint32_t board, uint32_t gem) {
  const int32_t n = int32_t(REX_LOAD_U32(board + 3052) - REX_LOAD_U32(board + 3048)) / 272;
  for (int32_t i = 0; i < n; ++i) {
    const uint32_t e = REX_LOAD_U32(board + 3048) + 272u * uint32_t(i);
    if (REX_LOAD_U8(e + 264) || !REX_LOAD_U8(e + 256) || REX_LOAD_U32(e + 260)) continue;
    if (REX_LOAD_U32(e) == gem || REX_LOAD_U32(e + 4) == gem) return true;
  }
  return false;
}

// The curve's value as the search reads it (sub_82420BD8; it also notes the value in +64, as the search would).
inline double CurveOut(PPCContext& ctx, uint8_t* base, uint32_t curve) {
  if (cv::Mode() == 1) return cv::OutVal(ctx, base, curve);
  cv::GuestFrame g(ctx, base);
  ctx.r3.u64 = curve; ctx.lr = 0x82A2A410u;
  sub_82420BD8(ctx, base);
  return ctx.f1.f64;
}

// The search's per-gem test, in its order: only a gem that passes can be part of a run.
inline bool Counts(PPCContext& ctx, uint8_t* base, uint32_t board, uint32_t gem) {
  if (int32_t(REX_LOAD_U32(gem + 36)) == 6 || InSwap(base, board, gem) || !REX_LOAD_U8(gem + 406) ||
      REX_LOAD_U32(gem + 592) != 0)
    return false;
  if (CurveOut(ctx, base, gem + 432) != 0.0) return false;
  return (REX_LOAD_U32(gem + 584) & 0x2000u) == 0;
}

// Is there a triple of equal colours (not -1) along a row or a column? Marks its cells in `in` when given.
inline bool Triples(const int32_t* colour, bool* in) {
  bool any = false;
  for (uint32_t line = 0; line < 8; ++line)
    for (uint32_t i = 2; i < 8; ++i) {
      const int32_t across = colour[8 * line + i], down = colour[8 * i + line];
      if (across != -1 && across == colour[8 * line + i - 1] && across == colour[8 * line + i - 2]) {
        if (!in) return true;
        any = in[8 * line + i] = in[8 * line + i - 1] = in[8 * line + i - 2] = true;
      }
      if (down != -1 && down == colour[8 * (i - 1) + line] && down == colour[8 * (i - 2) + line]) {
        if (!in) return true;
        any = in[8 * i + line] = in[8 * (i - 1) + line] = in[8 * (i - 2) + line] = true;
      }
    }
  return any;
}

// Could there be a run? Colours as the search reads them: +572 for a gem changed in this update (+560), +576 otherwise.
inline bool Possible(PPCContext& ctx, uint8_t* base, uint32_t board) {
  const uint32_t update = REX_LOAD_U32(board + 36);
  int32_t colour[64];
  uint32_t gems[64];
  for (uint32_t i = 0; i < 64; ++i) {
    const uint32_t gem = gems[i] = REX_LOAD_U32(board + kCells + 4 * i);
    colour[i] = !gem ? -1 : int32_t(REX_LOAD_U32(gem + (REX_LOAD_U32(gem + 560) == update ? 572 : 576)));
  }
  bool in[64] = {};
  if (!Triples(colour, in)) return false;
  // The curve may call the game's own functions, which change the registers that carry the search's arguments (board r3,
  // flag r4, gems r5 and r6) and other volatile ones: the search (or the check) must start from the registers it was given.
  const PPCContext given = ctx;
  for (uint32_t i = 0; i < 64; ++i)
    if (in[i] && !Counts(ctx, base, board, gems[i])) colour[i] = -1;
  ctx = given;
  if (Triples(colour, nullptr)) return true;
  ++s_by_state;
  return false;
}

inline bool s_original = false;

inline void Check(PPCContext& ctx, uint8_t* base, uint32_t board) {
  constexpr uint32_t kBoard = 12800, kGem = 1680;
  static std::vector<uint8_t> before;
  before.resize(kBoard + 64 * kGem);
  uint32_t gems[64];
  std::memcpy(before.data(), REX_RAW_ADDR(board), kBoard);
  for (uint32_t i = 0; i < 64; ++i) {
    gems[i] = REX_LOAD_U32(board + kCells + 4 * i);
    if (gems[i]) std::memcpy(before.data() + kBoard + i * kGem, REX_RAW_ADDR(gems[i]), kGem);
  }
  s_original = true;
  sub_82A2A038(ctx, base);
  s_original = false;
  auto bad = [&](const char* what, uint32_t where, uint32_t want, uint32_t got) {
    if (++s_bad <= 30) Bj3MatchSkipReport(s_calls, s_skipped, s_by_state, s_bad, what, where, want, got);
  };
  if (ctx.r3.u32 != 0) bad("answer", 0, ctx.r3.u32, 0);
  auto same = [&](const char* what, uint32_t at, const uint8_t* old, uint32_t bytes, bool gem) {
    if (std::memcmp(REX_RAW_ADDR(at), old, bytes) == 0) return;
    for (uint32_t o = 0; o < bytes; o += 4) {
      uint32_t was;
      std::memcpy(&was, old + o, 4);
      was = __builtin_bswap32(was);
      if (REX_LOAD_U32(at + o) == was || (gem && (o == 496 || o == 500))) continue;
      bad(what, o, REX_LOAD_U32(at + o), was);
    }
  };
  same("board changed", board, before.data(), kBoard, false);
  for (uint32_t i = 0; i < 64; ++i)
    if (gems[i]) same("gem changed", gems[i], before.data() + kBoard + i * kGem, kGem, true);
}

inline bool Hook(PPCContext& ctx, uint8_t* base) {
  if (s_original || !On()) return false;
  const uint32_t board = ctx.r3.u32;
  ++s_calls;
  const bool report = CheckOn() && s_calls % 1000 == 0;
  if (report) Bj3MatchSkipReport(s_calls, s_skipped, s_by_state, s_bad, nullptr, 0, 0, 0);
  if (Possible(ctx, base, board)) return false;
  ++s_skipped;
  if (CheckOn()) Check(ctx, base, board); else ctx.r3.u64 = 0;
  return true;
}
}  // namespace bejeweled3::matchskip
