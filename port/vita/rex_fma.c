// Correctly rounded double fused multiply-add for CPUs without FMA (the Vita's Cortex-A9, VFPv3).
//
// Why (port/OPTIMIZATIONS.md F1): the generated code turns every PowerPC fmadd/fmsub/fnmadd/fnmsub (and the
// single forms) into std::fma in double precision, 5,757 sites. VitaSDK's newlib fma is one vmla.f64 (multiply,
// round, add, round), which differs from the 360 and from the PC reference whenever the product is inexact.
// This file defines fma() so the link takes it before libm's. Round to nearest even only (the game never
// changes the rounding mode); no floating-point exception flags are raised on purpose.
//
// Fast path: when the two multiplicands have at most 53 significant bits between them (always true for
// operands that came from floats: 24 + 24) and the product is a finite normal number, x*y is exact, so
// x*y + z rounds once, which is the definition of fma. Everything else goes through exact integer arithmetic
// on a 128-bit accumulator built from uint64_t (GCC has no __int128 on 32-bit ARM).

#include <stdint.h>
#include <string.h>

#ifndef REX_FMA_NAME
#define REX_FMA_NAME fma
#endif

static inline uint64_t bits_of(double d) { uint64_t u; memcpy(&u, &d, 8); return u; }
static inline double double_of(uint64_t u) { double d; memcpy(&d, &u, 8); return d; }

typedef struct { uint64_t hi, lo; } u128;

static inline int clz64(uint64_t v) { return v ? __builtin_clzll(v) : 64; }
static inline int clz128(u128 v) { return v.hi ? __builtin_clzll(v.hi) : 64 + clz64(v.lo); }

static inline u128 mul64(uint64_t a, uint64_t b) {
  const uint64_t a0 = (uint32_t)a, a1 = a >> 32, b0 = (uint32_t)b, b1 = b >> 32;
  const uint64_t p00 = a0 * b0, p01 = a0 * b1, p10 = a1 * b0, p11 = a1 * b1;
  const uint64_t mid = (p00 >> 32) + (uint32_t)p01 + (uint32_t)p10;
  u128 r;
  r.lo = (mid << 32) | (uint32_t)p00;
  r.hi = p11 + (p01 >> 32) + (p10 >> 32) + (mid >> 32);
  return r;
}

static inline u128 shl128(u128 v, int s) {  // 0 <= s < 128
  if (s == 0) return v;
  if (s >= 64) { v.hi = v.lo << (s - 64); v.lo = 0; return v; }
  v.hi = (v.hi << s) | (v.lo >> (64 - s)); v.lo <<= s; return v;
}

// Shift right by s >= 0; bits shifted out are ORed into bit 0 (sticky).
static inline u128 shr128_sticky(u128 v, int s) {
  if (s == 0) return v;
  u128 r;
  if (s >= 128) { r.hi = 0; r.lo = (v.hi | v.lo) != 0; return r; }
  uint64_t lost;
  if (s >= 64) {
    lost = v.lo | (s > 64 ? v.hi << (128 - s) : 0);
    r.lo = s == 64 ? v.hi : v.hi >> (s - 64); r.hi = 0;
  } else {
    lost = v.lo << (64 - s);
    r.lo = (v.lo >> s) | (v.hi << (64 - s)); r.hi = v.hi >> s;
  }
  r.lo |= lost != 0;
  return r;
}

static inline int lt128(u128 a, u128 b) { return a.hi < b.hi || (a.hi == b.hi && a.lo < b.lo); }
static inline u128 add128(u128 a, u128 b) { u128 r; r.lo = a.lo + b.lo; r.hi = a.hi + b.hi + (r.lo < a.lo); return r; }
static inline u128 sub128(u128 a, u128 b) { u128 r; r.lo = a.lo - b.lo; r.hi = a.hi - b.hi - (a.lo < b.lo); return r; }

// Finite nonzero x as m * 2^e with m a 53-bit-or-less integer.
static inline uint64_t decompose(uint64_t u, int* e) {
  const int be = (int)((u >> 52) & 0x7FF);
  const uint64_t frac = u & 0x000FFFFFFFFFFFFFull;
  if (be == 0) { *e = -1074; return frac; }
  *e = be - 1075;
  return frac | (1ull << 52);
}

double REX_FMA_NAME(double x, double y, double z) {
  const uint64_t ux = bits_of(x), uy = bits_of(y), uz = bits_of(z);
  const int ex = (int)((ux >> 52) & 0x7FF), ey = (int)((uy >> 52) & 0x7FF), ez = (int)((uz >> 52) & 0x7FF);

  // Infinities and NaNs: x or y special makes the product special, and IEEE addition then gives the fma result.
  if (ex == 0x7FF || ey == 0x7FF) return x * y + z;
  // z special with a finite product: the result is z (the product cannot overflow an exact sum into the
  // opposite infinity, which x * y + z could do after rounding the product).
  if (ez == 0x7FF) return z + z;
  // A zero factor: the product is an exact signed zero and the addition rounds once.
  if ((ux << 1) == 0 || (uy << 1) == 0) return x * y + z;
  // z zero: the result is the product rounded once (its sign survives, unlike x * y + (+0) for a negative
  // product that rounds to -0).
  if ((uz << 1) == 0) return x * y;

  // Fast path: an exact product. (REX_FMA_NO_FAST_PATH: test builds that check the integer path on every input.)
#ifndef REX_FMA_NO_FAST_PATH
  {
    const uint64_t mx = ux & 0x000FFFFFFFFFFFFFull, my = uy & 0x000FFFFFFFFFFFFFull;
    // Significant bits of each (normal) mantissa counted from the implicit bit: 53 - trailing zeros.
    const int tx = mx ? __builtin_ctzll(mx) : 52, ty = my ? __builtin_ctzll(my) : 52;
    if (ex != 0 && ey != 0 && (53 - tx) + (53 - ty) <= 53) {
      const double p = x * y;
      const int ep = (int)((bits_of(p) >> 52) & 0x7FF);
      // ep > 1, not > 0: a product just below the smallest normal could round up to it and not be exact.
      if (ep > 1 && ep != 0x7FF) return p + z;
    }
  }
#endif

  int exx, eyy, ezz;
  const uint64_t mx = decompose(ux, &exx), my = decompose(uy, &eyy), mz = decompose(uz, &ezz);
  const int sp = (int)((ux ^ uy) >> 63), sz = (int)(uz >> 63);

  // Both terms as 128-bit integers with the top set bit at bit 124 (bit 125-127 free for the carry).
  u128 P = mul64(mx, my);
  int Ep = exx + eyy;
  {
    const int s = clz128(P) - 3;
    P = shl128(P, s); Ep -= s;
  }
  u128 Z = {0, mz};
  int Ez = ezz;
  {
    const int s = clz128(Z) - 3;
    Z = shl128(Z, s); Ez -= s;
  }

  // Align the smaller exponent to the larger one (sticky keeps the rounding exact: a term shifted right
  // by more than two places loses bits only far below the 53 bits kept, and a nearer one loses none, since
  // P has at least 19 and Z at least 72 trailing zero bits).
  u128 A, B;
  int E, sa, sb;
  if (Ep >= Ez) { A = P; sa = sp; B = shr128_sticky(Z, Ep - Ez); sb = sz; E = Ep; }
  else { A = Z; sa = sz; B = shr128_sticky(P, Ez - Ep); sb = sp; E = Ez; }

  u128 R;
  int sign;
  if (sa == sb) { R = add128(A, B); sign = sa; }
  else if (lt128(A, B)) { R = sub128(B, A); sign = sb; }
  else { R = sub128(A, B); sign = sa; }
  if ((R.hi | R.lo) == 0) return 0.0;  // exact cancellation: +0 in round to nearest

  // R * 2^E, top bit at position k: keep 53 bits, fewer in the subnormal range.
  const int k = 127 - clz128(R);
  const int emsb = k + E;
  int keep = emsb >= -1022 ? 53 : 53 - (-1022 - emsb);
  const uint64_t sbit = (uint64_t)sign << 63;
  if (keep < 0) return double_of(sbit);  // below half the smallest subnormal: rounds to zero
  const int shift = k + 1 - keep;  // bits below the kept ones (<= 0 after a deep cancellation: exact)
  uint64_t m;
  if (shift <= 0) {
    m = shl128(R, -shift).lo;
  } else {
    // m = R >> shift (it fits in 53 bits); the remainder R mod 2^shift is compared with 2^(shift-1).
    if (shift >= 128) m = 0;
    else if (shift >= 64) m = R.hi >> (shift - 64);
    else m = (R.lo >> shift) | (R.hi << (64 - shift));
    u128 rem;
    if (shift >= 128) rem = R;
    else if (shift >= 64) { rem.hi = shift == 64 ? 0 : (R.hi & ((1ull << (shift - 64)) - 1)); rem.lo = R.lo; }
    else { rem.hi = 0; rem.lo = R.lo & ((1ull << shift) - 1); }
    u128 half;
    if (shift - 1 >= 64) { half.hi = 1ull << (shift - 1 - 64); half.lo = 0; }
    else { half.hi = 0; half.lo = 1ull << (shift - 1); }
    if (lt128(half, rem) || (!lt128(rem, half) && (m & 1))) m++;
  }
  if (keep < 53) return double_of(sbit | m);  // subnormal; m == 2^52 carries into the smallest normal
  // Normal: m in [2^52, 2^53]; adding m (implicit bit included) to exponent field emsb+1022 carries correctly.
  const int64_t be = (int64_t)emsb + 1022;
  if (be + 1 >= 0x7FF) return double_of(sbit | 0x7FF0000000000000ull);  // overflow
  const uint64_t out = ((uint64_t)be << 52) + m;
  if (((out >> 52) & 0x7FF) == 0x7FF) return double_of(sbit | 0x7FF0000000000000ull);
  return double_of(sbit | out);
}
