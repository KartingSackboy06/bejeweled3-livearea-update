// The game's byte-stream readers and sprite records in native C++ (apply_vita_loader_native.py; 2026-12-19,
// port/NATIVE_REWRITE_PLAN.md). The loader thread (sprite definitions, number tables) decides how long the launch takes.
// Anything unusual (a position inside a byte, the end of the data) is left to the recompiled code.
// Off: ux0:data/bejeweled3/noloadnat.txt. Check: loadnatcheck.txt (each call is compared with the game's own code).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
DECLARE_REX_FUNC(sub_825172D8);
DECLARE_REX_FUNC(sub_82517290);
DECLARE_REX_FUNC(sub_82517568);
DECLARE_REX_FUNC(sub_82424908);
DECLARE_REX_FUNC(sub_82426B28);
DECLARE_REX_FUNC(sub_82427B48);
void Bejeweled3LoadNatCheck(int what, bool same);  // bejeweled3_frame_hooks.cpp

namespace bejeweled3::loadnat {
// The game's stream object: +4 data, +8 end of data, +24 position in bits.
constexpr uint32_t kData = 4, kEnd = 8, kBits = 24;
// The game's sprite record.
constexpr uint32_t kRecord = 100, kMatrix = 28, kFlag = 64, kRect = 68, kColour = 84;

inline bool File(const char* f) { std::FILE* h = std::fopen(f, "rb"); if (h) std::fclose(h); return h != nullptr; }
inline int Mode() {  // 0 off, 1 on, 2 check
  static const int mode = File("ux0:data/bejeweled3/noloadnat.txt") ? 0 : File("ux0:data/bejeweled3/loadnatcheck.txt") ? 2 : 1;
  return mode;
}
inline thread_local bool t_inside = false;  // check mode: the game's own code is running

// The address of the next 'bytes' bytes; false if the recompiled code has to do it.
inline bool Next(uint8_t* base, uint32_t s, int32_t bytes, uint32_t& at, int32_t& bits) {
  bits = int32_t(REX_LOAD_U32(s + kBits));
  if (bits < 0 || (bits & 7) || bytes <= 0) return false;
  const uint32_t data = REX_LOAD_U32(s + kData);
  const int32_t size = int32_t(REX_LOAD_U32(s + kEnd) - data), pos = bits >> 3;
  if (size < bytes || pos > size - bytes) return false;
  at = data + uint32_t(pos);
  return true;
}
template <class F>
inline void Compare(PPCContext& ctx, uint8_t* base, int what, F&& game, uint64_t r3, uint32_t s, int32_t bits) {
  t_inside = true;
  game(ctx, base);
  t_inside = false;
  Bejeweled3LoadNatCheck(what, ctx.r3.u64 == r3 && int32_t(REX_LOAD_U32(s + kBits)) == bits);
}

inline bool Read32(PPCContext& ctx, uint8_t* base) {  // sub_825172D8: little-endian
  const int mode = Mode();
  if (!mode) return false;
  const uint32_t s = ctx.r3.u32;
  uint32_t at;
  int32_t bits;
  if (!Next(base, s, 4, at, bits)) return false;
  const uint64_t v = __builtin_bswap32(REX_LOAD_U32(at));
  if (mode == 2) {
    if (t_inside) return false;
    Compare(ctx, base, 0, sub_825172D8, v, s, bits + 32);
    return true;
  }
  REX_STORE_U32(s + kBits, uint32_t(bits + 32));
  ctx.r3.u64 = v;
  return true;
}
inline bool Read16(PPCContext& ctx, uint8_t* base) {  // sub_82517290: little-endian, signed
  const int mode = Mode();
  if (!mode) return false;
  const uint32_t s = ctx.r3.u32;
  uint32_t at;
  int32_t bits;
  if (!Next(base, s, 2, at, bits)) return false;
  const int64_t v = int16_t(__builtin_bswap16(REX_LOAD_U16(at)));
  if (mode == 2) {
    if (t_inside) return false;
    Compare(ctx, base, 1, sub_82517290, uint64_t(v), s, bits + 16);
    return true;
  }
  REX_STORE_U32(s + kBits, uint32_t(bits + 16));
  ctx.r3.s64 = v;
  return true;
}
inline bool ReadBlock(PPCContext& ctx, uint8_t* base) {  // sub_82517568: r4 destination, r5 bytes
  const int mode = Mode();
  if (!mode || (mode == 2 && t_inside)) return false;
  const uint32_t s = ctx.r3.u32, to = ctx.r4.u32;
  const int32_t n = ctx.r5.s32;
  uint32_t at;
  int32_t bits;
  if (!Next(base, s, n, at, bits) || n > 0x0FFFFFFF) return false;
  uint8_t *const d = REX_RAW_ADDR(to), *const f = REX_RAW_ADDR(at);
  if (d < f + n && f < d + n) return false;
  if (mode == 2) {
    t_inside = true;
    sub_82517568(ctx, base);
    t_inside = false;
    Bejeweled3LoadNatCheck(2, !std::memcmp(d, f, size_t(n)) && int32_t(REX_LOAD_U32(s + kBits)) == bits + n * 8);
    return true;
  }
  std::memcpy(d, f, size_t(n));
  REX_STORE_U32(s + kBits, uint32_t(bits + n * 8));
  ctx.r3.u64 = f[n - 1];
  return true;
}

// What the game's constructor sets: identity matrix, empty rectangle, colour 0, 0, 0, 255 (the rest stays as it is).
inline void Defaults(uint8_t* p) {
  static const uint8_t kOne[4] = {0x3F, 0x80, 0, 0};
  std::memset(p + kMatrix, 0, 36);
  for (uint32_t i = 0; i < 3; ++i) std::memcpy(p + kMatrix + i * 16, kOne, 4);
  std::memset(p + kRect, 0, 32);
  p[kColour + 15] = 255;
}
inline bool SameSet(const uint8_t* a, const uint8_t* b) {
  return !std::memcmp(a + kMatrix, b + kMatrix, 36) && !std::memcmp(a + kRect, b + kRect, 32);
}
inline bool SameRecord(const uint8_t* a, const uint8_t* b) {  // without the gaps between the members
  return !std::memcmp(a, b, 10) && !std::memcmp(a + 12, b + 12, 53) && !std::memcmp(a + kRect, b + kRect, 32);
}
inline bool Construct(PPCContext& ctx, uint8_t* base) {  // sub_82424908
  const int mode = Mode();
  if (!mode || (mode == 2 && t_inside)) return false;
  uint8_t* const p = REX_RAW_ADDR(ctx.r3.u32);
  if (mode == 2) {
    uint8_t want[kRecord] = {};
    Defaults(want);
    t_inside = true;
    sub_82424908(ctx, base);
    t_inside = false;
    Bejeweled3LoadNatCheck(3, SameSet(want, p));
    return true;
  }
  Defaults(p);
  return true;
}
inline bool Copy(PPCContext& ctx, uint8_t* base) {  // sub_82426B28: r3 to, r4 from
  const int mode = Mode();
  if (!mode || (mode == 2 && t_inside)) return false;
  uint8_t *const d = REX_RAW_ADDR(ctx.r3.u32), *const s = REX_RAW_ADDR(ctx.r4.u32);
  if (d < s + kRecord && s < d + kRecord) return false;
  if (mode == 2) {
    t_inside = true;
    sub_82426B28(ctx, base);
    t_inside = false;
    Bejeweled3LoadNatCheck(4, SameRecord(d, s));
    return true;
  }
  std::memcpy(d, s, 10);
  std::memcpy(d + 12, s + 12, 53);
  std::memcpy(d + kRect, s + kRect, 32);
  return true;
}
inline bool Fill(PPCContext& ctx, uint8_t* base) {  // sub_82427B48: r3 first record, r4 count
  const int mode = Mode();
  if (!mode || !ctx.r3.u32 || (mode == 2 && t_inside)) return false;
  uint8_t* const p = REX_RAW_ADDR(ctx.r3.u32);
  const uint32_t n = ctx.r4.u32;
  uint8_t one[kRecord] = {};  // the game leaves what its constructor does not set as it was on the stack
  Defaults(one);
  if (mode == 2) {
    t_inside = true;
    sub_82427B48(ctx, base);
    t_inside = false;
    bool same = true;
    for (uint32_t i = 0; i < n; ++i) same &= SameSet(one, p + i * kRecord);
    Bejeweled3LoadNatCheck(5, same);
    return true;
  }
  for (uint32_t i = 0; i < n; ++i) std::memcpy(p + i * kRecord, one, kRecord);
  return true;
}
}  // namespace bejeweled3::loadnat
