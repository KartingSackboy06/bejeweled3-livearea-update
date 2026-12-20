// bejeweled3-vita (apply_vita_mine_place.py, 2026-12-20): where the board's cells are, asked several times per gem and update.
//   PlaceY sub_82976368, PlaceX sub_829763C0 (board): the mode's own answer (board +13056, its methods +24 / +20) when above 0, else +11700 + 75 / +11696 + 523
//   DigY   sub_829E76D8 (Diamond Mine): +1472 + the board's place + the scroll while digging (sub_829E74D8, from the curve at +1224)
// The scroll is worked out again only when something it is made of changed. Off: ux0:data/bejeweled3/nomineplace.txt.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(sub_829E74D8);

namespace bejeweled3::mineplace {
inline bool On() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nomineplace.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
inline uint32_t Scroll(PPCContext& ctx, uint8_t* base, uint32_t mine, uint32_t board) {
  if (!REX_LOAD_U8(board + 13060)) return 0;
  static struct { uint32_t mine = 0, tick = 0, value = 0; uint8_t seen[152]; } k;  // +1192 .. +1343 (the numbers the curve is scaled with, and the curve)
  static uint8_t side = 0;
  const uint32_t curve = mine + 1224, clock = REX_LOAD_U32(curve + 44);
  const bool plain = !REX_LOAD_U32(curve + 52) && !REX_LOAD_U32(curve + 48);
  auto tick = [&] { return REX_LOAD_U8(curve + 101) && clock ? REX_LOAD_U32(clock) : 0; };
  if (plain && k.mine == mine && k.tick == tick() && side == REX_LOAD_U8(mine + 1543) && std::memcmp(k.seen, REX_RAW_ADDR(mine + 1192), 152) == 0)
    return k.value;
  const uint64_t r3 = ctx.r3.u64, lr = ctx.lr;
  ctx.r3.u64 = mine;
  ctx.lr = 0x829E76FCu;
  sub_829E74D8(ctx, base);
  k.value = ctx.r3.u32;
  ctx.r3.u64 = r3, ctx.lr = lr;
  k.mine = plain ? mine : 0, k.tick = tick(), side = REX_LOAD_U8(mine + 1543);
  std::memcpy(k.seen, REX_RAW_ADDR(mine + 1192), 152);
  return k.value;
}
inline int32_t DigPlace(PPCContext& ctx, uint8_t* base, uint32_t mine) {
  const uint32_t board = REX_LOAD_U32(mine + 260);
  return int32_t(Scroll(ctx, base, mine, board) + REX_LOAD_U32(mine + 1472) + REX_LOAD_U32(board + 11700) + 75u);
}
inline bool DigY(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  ctx.r3.s64 = DigPlace(ctx, base, ctx.r3.u32);
  return true;
}
inline bool PlaceY(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t board = ctx.r3.u32, mode = REX_LOAD_U32(board + 13056);
  int32_t v = 0;
  if (mode) {
    if (REX_LOAD_U32(REX_LOAD_U32(mode) + 24) != 0x829E76D8u) return false;
    v = DigPlace(ctx, base, mode);
  }
  ctx.r3.s64 = v > 0 ? v : int32_t(REX_LOAD_U32(board + 11700) + 75u);
  return true;
}
inline bool PlaceX(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t board = ctx.r3.u32, mode = REX_LOAD_U32(board + 13056);
  int32_t v = 0;
  if (mode) {
    if (REX_LOAD_U32(REX_LOAD_U32(mode) + 20) != 0x829E6D18u) return false;
    v = int32_t(REX_LOAD_U32(REX_LOAD_U32(mode + 260) + 11696) + REX_LOAD_U32(mode + 1468) + 523u);
  }
  ctx.r3.s64 = v > 0 ? v : int32_t(REX_LOAD_U32(board + 11696) + 523u);
  return true;
}
}  // namespace bejeweled3::mineplace
