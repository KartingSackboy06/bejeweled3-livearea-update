// bejeweled3-vita (apply_vita_gemupd_native.py, 2026-12-19): the per-gem update sub_82993608 (gem r3) runs for all 64 gems
// on every update. For a plain gem (no flame, lightning or other effect flag, no shake, no effects of its own) it only steps
// two curves, writes a zero shake offset and asks the board four times for a position it does not use. That is done here;
// every other gem, and every board whose position functions are not the plain getters below, runs the game's code.
// Off: ux0:data/bejeweled3/nogemupd.txt. Check: gemupdcheck.txt runs both from the same state and compares the gem's bytes.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(__imp__sub_82420D80);
void Bj3GemUpdReport(uint64_t calls, uint64_t plain, uint64_t bad, uint32_t where, uint32_t want, uint32_t got);

namespace bejeweled3::gemupd {
inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/nogemupd.txt"); return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/gemupdcheck.txt"); return on; }

constexpr uint32_t kFlags = 0x80u | 0x200u | 2u | 1u;  // the flags the game's code acts on

// Getters that only add a constant to a field of the board.
inline bool PlainBoard(uint8_t* base, uint32_t board) {
  static uint32_t s_vtable = 0;
  static bool s_plain = false;
  const uint32_t vt = REX_LOAD_U32(board);
  if (vt == s_vtable) return s_plain;
  const uint32_t x = REX_LOAD_U32(vt + 700), y = REX_LOAD_U32(vt + 704);
  s_vtable = vt;
  s_plain = x == 0x82A0F7E8u && (y == 0x82A0F7D8u || y == 0x82954DB0u || y == 0x8297EBE0u || y == 0x829CF970u || y == 0x82A0B8F8u);
  return s_plain;
}
inline bool Plain(uint8_t* base, uint32_t gem) {
  if (REX_LOAD_U32(gem + 584) & kFlags) return false;
  const uint32_t v = REX_LOAD_U32(gem + 644);
  float shake;
  std::memcpy(&shake, &v, 4);
  if (shake > 0.0f) return false;  // not a number counts as no shake, as in the game
  if (int32_t((REX_LOAD_U32(gem + 1664) - REX_LOAD_U32(gem + 1660)) & ~3u) > 0) return false;
  return PlainBoard(base, REX_LOAD_U32(gem));
}
inline void Step(PPCContext& ctx, uint8_t* base, uint32_t curve) {  // sub_82420D80: does nothing for a step of 0
  if ((REX_LOAD_U64(curve + 8) << 1) == 0) return;
  ctx.r3.u64 = curve;
  __imp__sub_82420D80(ctx, base);
}
inline void Update(PPCContext& ctx, uint8_t* base, uint32_t gem) {
  Step(ctx, base, gem + 1408);
  Step(ctx, base, gem + 1288);
  REX_STORE_U32(gem + 636, 0);
  REX_STORE_U32(gem + 632, 0);
}

inline uint64_t s_calls = 0, s_plain_calls = 0, s_bad = 0;
inline bool s_original = false;
template <class Run>
inline bool Hook(PPCContext& ctx, uint8_t* base, Run run) {
  if (s_original || !On()) return false;
  const uint32_t gem = ctx.r3.u32;
  const bool check = CheckOn();
  if (check && ++s_calls % 100000 == 0) Bj3GemUpdReport(s_calls, s_plain_calls, s_bad, 0, 0, 0);
  if (!Plain(base, gem)) return false;
  if (!check) { Update(ctx, base, gem); return true; }
  ++s_plain_calls;
  constexpr uint32_t kGem = 1680;
  static uint8_t before[kGem], mine[kGem];
  uint8_t* at = reinterpret_cast<uint8_t*>(REX_RAW_ADDR(gem));
  std::memcpy(before, at, kGem);
  Update(ctx, base, gem);
  std::memcpy(mine, at, kGem);
  std::memcpy(at, before, kGem);
  ctx.r3.u64 = gem;
  s_original = true;
  run();
  s_original = false;
  if (std::memcmp(at, mine, kGem) != 0)
    for (uint32_t o = 0; o < kGem; o += 4) {
      uint32_t m;
      std::memcpy(&m, mine + o, 4);
      m = __builtin_bswap32(m);
      if (m != REX_LOAD_U32(gem + o) && ++s_bad <= 30) Bj3GemUpdReport(s_calls, s_plain_calls, s_bad, o + 1, REX_LOAD_U32(gem + o), m);
    }
  return true;
}
}  // namespace bejeweled3::gemupd
