// bejeweled3-vita: DrawPrimitiveUP (sub_8255EB80) without the begin / copy / end detour. apply_vita_draw_up.py puts this in front of it.
//
// The game asks Direct3D for room (BeginVertices), copies its finished vertices there and ends. The renderer could not
// know when they were written, so it held each draw back until the next Direct3D call: about six locks, a map entry made
// and freed, and the vertices copied twice, ~46 us a draw. Here the vertices are complete already: the draw is queued at
// once by the renderer's path for draws that come with their data (QueueDraw). Same states, same vertices, same order.
// Off: ux0:data/bejeweled3/nodrawup.txt.
#pragma once
#include <cstdint>
#include <cstdio>

REX_EXTERN(sub_8246B3D0);
// hooks/draw.cpp: false when the renderer cannot take it this way (the game's own path then runs).
bool Bj3DrawUpReady(uint32_t device, uint32_t bytes);
void Bj3DrawUp(uint32_t device, uint32_t primitive, uint32_t count, uint32_t data, uint32_t stride);

namespace bejeweled3::drawup {

inline bool On() {
  static const bool on = [] {
#if defined(__vita__)
    std::FILE* f = std::fopen("ux0:data/bejeweled3/nodrawup.txt", "rb");
#else
    std::FILE* f = std::fopen("nodrawup.txt", "rb");
#endif
    if (f) std::fclose(f);
    return f == nullptr;
  }();
  return on;
}

// sub_8255EB80(r3 device wrapper, r4 the game's primitive type, r5 primitives, r6 vertices, r7 stride).
inline bool Draw(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t wrapper = ctx.r3.u32, kind = ctx.r4.u32, data = ctx.r6.u32, stride = ctx.r7.u32;
  uint32_t count = ctx.r5.u32, primitive;
  switch (kind) {
    case 3: primitive = 3; count += 1; break;  // line strip
    case 4: primitive = 4; count *= 3; break;  // triangle list
    case 5: primitive = 6; count += 2; break;  // triangle strip
    case 6: primitive = 5; count += 2; break;  // triangle fan
    default: return false;
  }
  if (!count || !data || !stride || count > 0x10000 || stride > 256) return false;
  if (!Bj3DrawUpReady(REX_LOAD_U32(wrapper + 140), count * stride)) return false;
  // The changed states go to the device first, as in the game's function.
  const uint32_t sp = ctx.r1.u32;
  const uint64_t lr = ctx.lr;
  REX_STORE_U32(sp - 128, sp);
  ctx.r1.u32 = sp - 128;
  ctx.r3.u64 = REX_LOAD_U32(wrapper + 116);
  ctx.lr = 0x8255EBA8;
  sub_8246B3D0(ctx, base);
  ctx.r1.u32 = sp;
  ctx.lr = lr;
  Bj3DrawUp(REX_LOAD_U32(wrapper + 140), primitive, count, data, stride);
  return true;
}

}  // namespace bejeweled3::drawup
