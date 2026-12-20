// bejeweled3-vita (apply_vita_matchskip_native.py, 2026-12-19): the board's search for matches, sub_82A2A038 (board r3, flag r4,
// gems r5 and r6) -> r3. It runs on every update, also with nothing moving: seven trees on the heap, every cell twice.
// It walks the 8 x 8 cells along both directions and acts only on a run of three or more gems of one colour that also pass its
// other tests (settled, not locked, not swapping, ...). Here the colours alone are scanned first. Without three equal
// neighbours no run can pass the full tests either: everything after the scan works on empty lists and the answer is 0.
// Game logic: any possible run goes to the game's own code, unchanged.
// Off: ux0:data/bejeweled3/nomatchskip.txt. Check: matchcheck.txt runs the game's code anyway; its answer has to be 0, and the
// board and its gems have to stay the same (the last curve value noted in a gem, 432 + 64, may change: it is worked out again
// before every use).
#pragma once
#include <cstdio>
#include <cstring>
#include <vector>

REX_EXTERN(sub_82A2A038);
void Bj3MatchSkipReport(uint64_t calls, uint64_t skipped, uint64_t bad, const char* what, uint32_t where, uint32_t want, uint32_t got);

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

// Could there be a run? Colours as the search reads them: +572 for a gem changed in this update (+560), +576 otherwise.
inline bool Possible(uint8_t* base, uint32_t board) {
  const uint32_t update = REX_LOAD_U32(board + 36);
  int32_t colour[64];
  for (uint32_t i = 0; i < 64; ++i) {
    const uint32_t gem = REX_LOAD_U32(board + kCells + 4 * i);
    colour[i] = !gem ? -1 : int32_t(REX_LOAD_U32(gem + (REX_LOAD_U32(gem + 560) == update ? 572 : 576)));
  }
  for (uint32_t line = 0; line < 8; ++line)
    for (uint32_t i = 2; i < 8; ++i) {
      const int32_t across = colour[8 * line + i], down = colour[8 * i + line];
      if (across != -1 && across == colour[8 * line + i - 1] && across == colour[8 * line + i - 2]) return true;
      if (down != -1 && down == colour[8 * (i - 1) + line] && down == colour[8 * (i - 2) + line]) return true;
    }
  return false;
}

inline uint64_t s_calls = 0, s_skipped = 0, s_bad = 0;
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
    if (++s_bad <= 30) Bj3MatchSkipReport(s_calls, s_skipped, s_bad, what, where, want, got);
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
  if (report) Bj3MatchSkipReport(s_calls, s_skipped, s_bad, nullptr, 0, 0, 0);
  if (Possible(base, board)) return false;
  ++s_skipped;
  if (CheckOn()) Check(ctx, base, board); else ctx.r3.u64 = 0;
  return true;
}
}  // namespace bejeweled3::matchskip
