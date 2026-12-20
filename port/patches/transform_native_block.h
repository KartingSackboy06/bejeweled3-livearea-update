#pragma once
// bejeweled3-vita (apply_vita_transform_native.py, 2026-12-18): included by the generated files that hold
// sub_8243AF58, sub_8243AE38 and sub_822E00F0 (after bejeweled3_pch.h: the REX_LOAD/REX_STORE macros).
#include <cmath>
#include <cstdio>
#include <cstring>
// bejeweled3-vita (apply_vita_transform_native.py): native Sexy Transform rotation (draw-side matrix math only).
// Transform layout: +0 the 3x3 row-major matrix, +36 matrix to rebuild, +37 complex, +38 has rotation,
// +39 has scale, +40/+44 translation, +48/+52 second translation, +56/+60 scale, +64 rotation.
namespace bj3xf {
inline float LF(uint8_t* base, uint32_t a) { uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; }
inline void SF(uint8_t* base, uint32_t a, float f) { uint32_t v; std::memcpy(&v, &f, 4); REX_STORE_U32(a, v); }
inline bool On() {
  static int on = -1;
  if (on < 0) { FILE* f = std::fopen("ux0:data/bejeweled3/noxf.txt", "rb"); if (f) std::fclose(f); on = f ? 0 : 1; }
  return on != 0;
}
// sub_822E00F0: m = R x m, R = [c s 0; -s c 0; 0 0 1] (the product as sub_822DFF80 orders it, unfused).
inline void Rotate2D(uint8_t* base, uint32_t m, double rot) {
  const float s = float(std::sin(rot)), c = float(std::cos(rot));
  const float zero = LF(base, 0x820007B4u), one = LF(base, 0x820014F0u);
  const float R[9] = {c, s, zero, -s, c, zero, zero, zero, one};
  float M[9], O[9];
  for (int i = 0; i < 9; ++i) M[i] = LF(base, m + 4 * i);
  for (int i = 0; i < 3; ++i)
    for (int j = 0; j < 3; ++j)
      O[3 * i + j] = float(double(R[3 * i]) * M[j] + double(R[3 * i + 1]) * M[3 + j] + double(R[3 * i + 2]) * M[6 + j]);
  for (int i = 0; i < 9; ++i) SF(base, m + 4 * i, O[i]);
}
// sub_8243AE38
inline void MakeComplex(uint8_t* base, uint32_t t) {
  if (REX_LOAD_U8(t + 36) == 0) return;
  const float zero = LF(base, 0x820007B4u), one = LF(base, 0x820014F0u);
  SF(base, t + 8, LF(base, t + 40));
  SF(base, t + 20, LF(base, t + 44));
  REX_STORE_U8(t + 36, 0);
  SF(base, t + 28, zero); SF(base, t + 24, zero); SF(base, t + 12, zero); SF(base, t + 4, zero);
  SF(base, t + 16, one); SF(base, t + 0, one); SF(base, t + 32, one);
  if (REX_LOAD_U8(t + 39)) {
    SF(base, t + 0, LF(base, t + 56));
    SF(base, t + 16, LF(base, t + 60));
  } else if (REX_LOAD_U8(t + 38)) {
    Rotate2D(base, t, double(LF(base, t + 64)));
  }
  const float tx2 = LF(base, t + 48), ty2 = LF(base, t + 52);
  if (tx2 != zero || ty2 != zero) {
    SF(base, t + 8, float(double(tx2) + double(LF(base, t + 8))));
    SF(base, t + 20, float(double(ty2) + double(LF(base, t + 20))));
  }
}
}  // namespace bj3xf
inline bool Bj3XfRotate2D(PPCContext& ctx, uint8_t* base) {
  if (!bj3xf::On()) return false;
  bj3xf::Rotate2D(base, ctx.r3.u32, ctx.f1.f64);
  return true;
}
inline bool Bj3XfMakeComplex(PPCContext& ctx, uint8_t* base) {
  if (!bj3xf::On()) return false;
  bj3xf::MakeComplex(base, ctx.r3.u32);
  return true;
}
// sub_8243AF58: Transform::RotateRad(this r3, rot f1)
inline bool Bj3XfRotate(PPCContext& ctx, uint8_t* base) {
  if (!bj3xf::On()) return false;
  const uint32_t t = ctx.r3.u32;
  const double rot = ctx.f1.f64;
  if (REX_LOAD_U8(t + 37) == 0) {
    if (REX_LOAD_U8(t + 39) == 0) {
      bj3xf::SF(base, t + 64, float(double(bj3xf::LF(base, t + 64)) + rot));
      REX_STORE_U8(t + 36, 1);
      REX_STORE_U8(t + 38, 1);
      return true;
    }
    REX_STORE_U8(t + 37, 1);
    bj3xf::MakeComplex(base, t);
  }
  bj3xf::Rotate2D(base, t, rot);
  return true;
}
