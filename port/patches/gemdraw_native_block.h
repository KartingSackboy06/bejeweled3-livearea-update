// bejeweled3-vita (apply_vita_gemdraw_native.py, 2026-12-19): drawing one gem, sub_82A32330 (board r3, graphics r4, gem r5,
// scale f1), for a plain gem: no effect flags, not being swapped, not spinning, no countdown bar, full size. The game then
// works out two curves, a position and a colour, draws one picture and asks for the lights. That is done here in the same
// order with the same arithmetic; every other gem, and any board state this code does not know, runs the game's code.
// Two of the game's calls end at once on a quiet board and are only made when they have something to do: 82A1F450 (lightning
// bolts in the list at board +4632) and 82A1EF20 (the wave of light: its curve at board +10048 exists and has not finished).
// Off: ux0:data/bejeweled3/nogemdraw.txt. Check: gemdrawcheck.txt only works the picture out, lets the game draw and compares
// picture, position, frame, colour and the curves' last values.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "bj3_gemstill_native.h"

REX_EXTERN(sub_8240B9F0);
REX_EXTERN(sub_8240E160);
REX_EXTERN(sub_82A1EF20);
REX_EXTERN(sub_82A1F450);
REX_EXTERN(sub_82A28A58);
void Bj3GemDrawReport(uint64_t gems, uint64_t plain, uint64_t hidden, uint64_t bad, const char* what, uint32_t want, uint32_t got);
void Bj3GemDrawReasons(const uint64_t* why, uint64_t bolts, uint64_t waves);

namespace bejeweled3::gemdraw {
inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/nogemdraw.txt") && gemstill::Mode() != 0; return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/gemdrawcheck.txt"); return on; }

// Flags the game's code acts on here or in 82A12A40 (gem +584).
constexpr uint32_t kFlags = 0x1u | 0x2u | 0x4u | 0x10u | 0x20u | 0x40u | 0x80u | 0x100u | 0x200u | 0x800u | 0x1000u | 0x2000u;
constexpr uint32_t kApp = 0x82FB23DCu, kQueue = 0x82FB23F4u, kPicture = 0x82FAF390u;

struct Picture { uint32_t img = 0, x = 0, y = 0, cel = 0, rgba[4] = {}, colorize = 0; };
inline Picture s_seen;
inline int s_armed = 0;  // check mode: 1 = waiting for the gem's first picture, 2 = it was drawn
inline void Seen(PPCContext& ctx, uint8_t* base) {  // at the top of sub_8240E160
  if (s_armed != 1) return;
  s_armed = 2;
  const uint32_t g = ctx.r3.u32;
  s_seen = {ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, {}, REX_LOAD_U8(g + 104)};
  for (uint32_t i = 0; i < 4; ++i) s_seen.rgba[i] = REX_LOAD_U32(g + 80 + 4 * i);
}

// 0 = plain, else the reason why the game draws this gem (check mode counts them).
inline int NotPlain(uint8_t* base, uint32_t board, uint32_t g, uint32_t gem) {
  if ((REX_LOAD_U32(gem + 584) & kFlags) != 0) return 1;
  if (int32_t(REX_LOAD_U32(gem + 576)) < 0) return 2;
  if (REX_LOAD_U8(board + 10040) != 0) return 3;
  if (REX_LOAD_U32(board + 10524) != 0) return 4;
  if (REX_LOAD_U32(g + 120) == 0) return 5;
  if (!(cv::F(base, gem + 392) == 0.0)) return 6;
  if (cv::F(base, gem + 608) > 0.0) return 7;
  const uint32_t queue = REX_LOAD_U32(kQueue);
  if (REX_LOAD_U8(queue + 8) != 0 || REX_LOAD_U8(queue + 9) != 0) return 8;  // pictures are being collected
  return gemstill::InSwap(base, board, gem) ? 9 : 0;
}
inline uint64_t s_why[11] = {};  // 10 = drawn at another size
inline uint64_t s_bolts = 0, s_waves = 0;

inline bool Bolts(uint8_t* base, uint32_t board) {
  return int32_t((REX_LOAD_U32(board + 4636) - REX_LOAD_U32(board + 4632)) & ~3u) > 0;
}
// False: 82A1EF20 would find the curve off or finished (8241E1F0) and leave everything as it is.
inline bool Wave(PPCContext& ctx, uint8_t* base, uint32_t board) {
  const uint32_t curve = board + 10048;
  if (REX_LOAD_U32(curve + 4) == 0) return false;
  if (REX_LOAD_U8(curve + 99) != 1) return true;
  return REX_LOAD_U8(curve + 101) != 0 && !(cv::InVal(ctx, base, curve) == cv::D(base, curve + 88));
}
inline double Out(PPCContext& ctx, uint8_t* base, uint32_t curve) {  // GetOutVal
  if (!gemstill::ConstantCurve(base, curve)) return cv::OutVal(ctx, base, curve);
  const uint64_t v = REX_LOAD_U64(curve + 16);
  if (REX_LOAD_U64(curve + 64) != v) REX_STORE_U64(curve + 64, v);
  return cv::K(v);
}
inline int32_t Trunc(double v) { return int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(v)))); }
inline int32_t Scaled(int32_t size, int32_t v) { return int32_t(rex::ppc::divw(int32_t(int64_t(size) * int64_t(v)), 1200)); }

enum Result { kGame, kNothing, kDraw };
inline Result Work(PPCContext& ctx, uint8_t* base, uint32_t board, uint32_t gem, double scale, Picture& p) {
  const double size = double(float(Out(ctx, base, gem + 32)));
  const double curve = Out(ctx, base, gem + 152);
  ctx.r3.u64 = board; ctx.lr = 0x82A323C8u;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(board) + 716));
  const double alpha = double(float(ctx.f1.f64 * curve));
  if (alpha == 0.0) return kNothing;
  if (!(double(float(size * scale)) == 1.0)) return kGame;
  const uint32_t owner = REX_LOAD_U32(gem);
  ctx.r3.u64 = owner; ctx.lr = 0x82A32444u;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(owner) + 700));
  const double bx = double(float(REX_CVT_I64_F64(int64_t(ctx.r3.s32))));
  ctx.r3.u64 = owner; ctx.lr = 0x82A32488u;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(owner) + 704));
  const double by = double(float(REX_CVT_I64_F64(int64_t(ctx.r3.s32))));
  const int32_t x = Trunc(REX_FADDS(cv::F(base, gem + 632), REX_FADDS(bx, cv::F(base, gem + 16))));
  const int32_t y = Trunc(REX_FADDS(cv::F(base, gem + 636), REX_FADDS(by, cv::F(base, gem + 20))));
  const int32_t screen = int32_t(REX_LOAD_U32(REX_LOAD_U32(kApp) + 2160));
  p.img = REX_LOAD_U32(kPicture);
  p.x = uint32_t(Scaled(screen, x));
  p.y = uint32_t(Scaled(screen, y));
  p.cel = REX_LOAD_U32(gem + 576);
  p.rgba[0] = p.rgba[1] = p.rgba[2] = 255;
  p.rgba[3] = uint32_t(Trunc(double(float(alpha * 255.0))));
  p.colorize = 1;
  return kDraw;
}

inline uint64_t s_gems = 0, s_plain = 0, s_hidden = 0, s_bad = 0;
inline void Expect(const char* what, uint32_t want, uint32_t got) {
  if (want != got && ++s_bad <= 30) Bj3GemDrawReport(s_gems, s_plain, s_hidden, s_bad, what, want, got);
}

template <class Run>
inline bool Hook(PPCContext& ctx, uint8_t* base, Run run) {
  static bool inside = false;
  if (inside || !On()) return false;
  const uint32_t board = ctx.r3.u32, g = ctx.r4.u32, gem = ctx.r5.u32;
  const double scale = ctx.f1.f64;
  const bool check = CheckOn();
  if (check && ++s_gems % 50000 == 0) Bj3GemDrawReport(s_gems, s_plain, s_hidden, s_bad, nullptr, 0, 0), Bj3GemDrawReasons(s_why, s_bolts, s_waves);
  const int why = NotPlain(base, board, g, gem);
  if (check) ++s_why[why];
  if (why) return false;
  auto again = [&] { ctx.r3.u64 = board; ctx.r4.u64 = g; ctx.r5.u64 = gem; ctx.f1.f64 = scale; };
  Picture p;
  Result r;
  const uint64_t lr0 = ctx.lr;
  uint64_t last[2] = {REX_LOAD_U64(gem + 96), REX_LOAD_U64(gem + 216)};
  {
    cv::GuestFrame frame(ctx, base);
    r = Work(ctx, base, board, gem, scale, p);
    if (!check && r == kDraw) {
      REX_STORE_U8(g + 104, 1);
      for (uint32_t i = 0; i < 4; ++i) REX_STORE_U32(g + 80 + 4 * i, p.rgba[i]);
      ctx.r3.u64 = g; ctx.lr = 0x82A3271Cu;
      sub_8240B9F0(ctx, base);
      ctx.r3.u64 = g; ctx.r4.u64 = p.img; ctx.r5.u64 = p.x; ctx.r6.u64 = p.y; ctx.r7.u64 = p.cel; ctx.lr = 0x829CB2C0u;
      sub_8240E160(ctx, base);
      ctx.r3.u64 = board; ctx.r4.u64 = g; ctx.r5.u64 = gem; ctx.lr = 0x82A32F78u;
      sub_82A28A58(ctx, base);
      if (Bolts(base, board)) {
        ctx.r3.u64 = board; ctx.r4.u64 = g; ctx.r5.u64 = gem; ctx.lr = 0x82A32F88u;
        sub_82A1F450(ctx, base);
      }
      if (Wave(ctx, base, board)) {
        ctx.r3.u64 = board; ctx.r4.u64 = g; ctx.r5.u64 = gem; ctx.lr = 0x82A32F98u;
        sub_82A1EF20(ctx, base);
      }
      REX_STORE_U8(g + 104, 0);
    }
  }
  ctx.lr = lr0;
  if (r == kGame) { if (check) ++s_why[10]; again(); return false; }
  if (!check) return true;
  ++s_plain;
  if (r == kNothing) ++s_hidden;
  if (Bolts(base, board)) ++s_bolts;
  if (Wave(ctx, base, board)) ++s_waves;
  for (uint32_t i = 0; i < 2; ++i) {  // back to the start, so the game's code has to leave the same
    const uint32_t at = gem + (i ? 216 : 96);
    const uint64_t mine = REX_LOAD_U64(at);
    REX_STORE_U64(at, last[i]);
    last[i] = mine;
  }
  again();
  s_armed = 1;
  inside = true;
  run();
  inside = false;
  const bool drawn = s_armed == 2;
  s_armed = 0;
  Expect("drawn", drawn, r == kDraw);
  Expect("size curve", uint32_t(REX_LOAD_U64(gem + 96) != last[0]), 0);
  Expect("opacity curve", uint32_t(REX_LOAD_U64(gem + 216) != last[1]), 0);
  if (drawn && r == kDraw) {
    Expect("picture", s_seen.img, p.img);
    Expect("x", s_seen.x, p.x);
    Expect("y", s_seen.y, p.y);
    Expect("frame", s_seen.cel, p.cel);
    Expect("colour on", s_seen.colorize, p.colorize);
    for (uint32_t i = 0; i < 4; ++i) Expect("colour", s_seen.rgba[i], p.rgba[i]);
    Expect("colour off again", REX_LOAD_U8(g + 104), 0);
  }
  return true;
}
}  // namespace bejeweled3::gemdraw
