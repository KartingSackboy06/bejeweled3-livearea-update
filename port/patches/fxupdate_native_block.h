// bejeweled3-vita (apply_vita_fxupdate_native.py, 2026-12-18): native sub_829D8BB8, the effects manager's per-tick
// motion of one effect list (this r3, list r4): velocity, acceleration, fade, size, rotation, end of life. The same
// single-precision operations in the same order on the same fields (~700 effects of ~470 bytes with two flame gems), with
// the fields of one effect read once and the next effects prefetched. Off: ux0:data/bejeweled3/nofxu.txt.
#pragma once
#include <cstdio>
#include <cstring>

namespace bejeweled3::fxu {
inline bool On() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/nofxu.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0;
}
inline bool Update(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t self = ctx.r3.u32, lst = self + ctx.r4.u32 * 16;
  const uint32_t lo = REX_LOAD_U32(lst + 164), hi = REX_LOAD_U32(lst + 168);  // the loop changes no list
  if (lo == hi) return true;
  auto K = [&](uint32_t off) { const uint32_t v = REX_LOAD_U32(0x82277660u + off); float f; std::memcpy(&f, &v, 4); return f; };
  const float k676 = K(676), k656 = K(656), k244 = K(244);
  for (uint32_t it = lo; it != hi; it += 4) {
    const uint32_t e = REX_LOAD_U32(it);
    if (hi - it > 8) {
      const uint8_t* n = reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(it + 8)));
      __builtin_prefetch(n, 1); __builtin_prefetch(n + 32, 1); __builtin_prefetch(n + 64, 1); __builtin_prefetch(n + 96, 1);
      __builtin_prefetch(n + 144, 1); __builtin_prefetch(n + 444, 1);
    }
    auto L = [&](uint32_t o) { const uint32_t v = REX_LOAD_U32(e + o); float f; std::memcpy(&f, &v, 4); return f; };
    auto S = [&](uint32_t o, float f) { uint32_t v; std::memcpy(&v, &f, 4); REX_STORE_U32(e + o, v); };
    const uint32_t flags = REX_LOAD_U32(e + 444), type = REX_LOAD_U32(e + 8);
    const float vx = L(28), vy = L(32), vz = L(36);
    const float vy2 = L(56) + vy;
    const float nx = vx + L(16), ny = L(20) + vy, nz = L(24) + vz;
    S(16, nx); S(20, ny); S(24, nz);
    S(28, L(44) * vx); S(32, vy2 * L(48)); S(36, L(52) * vz);
    float alpha = L(76), size = L(88);
    const float dsize = L(92), dalpha = L(80);
    bool dead = false;
    const float delay = (flags & 4u) ? L(64) : 0.0f;
    if ((flags & 4u) && delay > 0.0f) {
      const float d = delay - k676;
      S(64, d > 0.0f ? d : 0.0f);
    } else {
      alpha = dalpha + alpha;
      size = dsize + size;
    }
    S(144, L(148) + L(144));
    size = size + dsize;
    if (type == 6 || type == 4) {
      alpha = dalpha + alpha;
      if (!(alpha < 1.0f)) dead = true;
      REX_STORE_U32(e + 60, uint32_t(uint64_t(rex::ppc::fctiwz(double(alpha * k244)))));
    } else if (REX_LOAD_U32(e + 112) + REX_LOAD_U32(e + 116) == 0) {
      size = size + k656;
      alpha = alpha - k676;
      if (!(alpha > 0.0f)) dead = true;
    }
    const float lo_size = L(104), hi_size = L(108);
    if (size < lo_size) {
      size = lo_size;
      dead = true;
    } else if (size > hi_size) {
      if (flags & 1u) S(92, -dsize);
      size = hi_size;
    }
    S(88, size);
    const float top = L(84);
    if (alpha > top) {
      alpha = top;
      if (flags & 2u) S(80, -dalpha);
      else dead = true;
    } else if (!(alpha > 0.0f)) {
      dead = true;
    }
    S(76, alpha);
    if (dead) REX_STORE_U8(e + 448, 1);
  }
  return true;
}
}  // namespace bejeweled3::fxu
