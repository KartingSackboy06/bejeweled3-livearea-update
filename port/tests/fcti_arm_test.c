/* fctid / fctiw ARMv7 branches (patches/apply_vita_fcti.py) under qemu-arm, in all four FPSCR rounding modes, against
   an integer-only reference. tests/fcti_arm_test.sh pulls the two branches out of sdk/include/rex/ppc/diet_ops.h
   into fcti_arm_extract.h (fcti_arm_fctid_body / fcti_arm_fctiw_body), so the code tested is the code built.
   Freestanding (Linux syscalls); libgcc from VitaSDK for the 64-bit conversions. */
#include <stdint.h>
typedef int64_t i64;
#include "fcti_arm_extract.h"

static void sys_write(const char *s, int n) {
  register int r0 asm("r0") = 1; register const char *r1 asm("r1") = s; register int r2 asm("r2") = n;
  register int r7 asm("r7") = 4; asm volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
}
static void sys_exit(int c) { register int r0 asm("r0") = c; register int r7 asm("r7") = 1; asm volatile("svc 0" :: "r"(r0), "r"(r7)); for (;;) {} }
static void puts_(const char *s) { int n = 0; while (s[n]) n++; sys_write(s, n); }
static void putu(uint64_t v) { char b[24]; int i = 23; b[i] = 0; do { b[--i] = '0' + v % 10; v /= 10; } while (v); puts_(b + i); }
static void puthex(uint64_t v) { char b[17]; for (int i = 15; i >= 0; --i) { b[i] = "0123456789abcdef"[v & 15]; v >>= 4; } b[16] = 0; puts_(b); }

static void set_mode(unsigned m) {
  unsigned f; asm volatile("vmrs %0, fpscr" : "=r"(f)); f = (f & ~(3u << 22)) | (m << 22); asm volatile("vmsr fpscr, %0" :: "r"(f));
}
static double from_bits(uint64_t u) { double d; __builtin_memcpy(&d, &u, 8); return d; }
static uint64_t to_bits(double d) { uint64_t u; __builtin_memcpy(&u, &d, 8); return u; }

/* Round |v| < 2^63 to an integer in mode m (0 nearest-even, 1 +inf, 2 -inf, 3 zero), from the bits alone. */
static i64 ref_round(double v, unsigned m) {
  uint64_t u = to_bits(v); int neg = (int)(u >> 63); int e = (int)((u >> 52) & 0x7FF);
  uint64_t mant = (u & 0xFFFFFFFFFFFFFull) | (e ? 1ull << 52 : 0); if (!e) e = 1;
  int shift = 1075 - e; uint64_t ip, rem = 0, half = 0; int cmp; /* cmp: rem vs half: -1, 0, 1 */
  if (shift <= 0) { ip = mant << -shift; cmp = -2; /* exact */ }
  else if (shift >= 64) { ip = 0; cmp = mant ? -1 : -2; }
  else { ip = mant >> shift; rem = mant & ((1ull << shift) - 1); half = 1ull << (shift - 1);
         cmp = rem == 0 ? -2 : rem < half ? -1 : rem == half ? 0 : 1; }
  int inexact = cmp != -2, up = 0;
  if (inexact) {
    if (m == 0) up = cmp > 0 || (cmp == 0 && (ip & 1));
    else if (m == 1) up = !neg; else if (m == 2) up = neg;
  }
  ip += up;
  return neg ? -(i64)ip : (i64)ip;
}
static i64 ref_fctid(double v, unsigned m) {
  if (v >= 9223372036854775808.0) return INT64_MAX;
  if (v < -9223372036854775808.0) return INT64_MIN;
  return ref_round(v, m);  /* v = -2^63 exactly: -2^63 */
}
static i64 ref_fctiw(double v, unsigned m) {
  if (v >= 2147483647.0) return INT32_MAX;
  if (v < -9223372036854775808.0) return INT32_MIN;
  i64 r = ref_round(v, m);
  return r < INT32_MIN ? INT32_MIN : r;
}

static uint64_t s = 0x243F6A8885A308D3ull;
static uint64_t rnd(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static uint64_t cases, bad;
static void check(double v, unsigned m) {
  set_mode(m);
  i64 a = fcti_arm_fctid(v), b = fcti_arm_fctiw(v);
  set_mode(0);
  i64 ra = ref_fctid(v, m), rb = ref_fctiw(v, m);
  cases += 2;
  if (a != ra || b != rb) {
    if (bad < 8) { puts_("mode "); putu(m); puts_(" v="); puthex(to_bits(v)); puts_(" fctid "); puthex(a); puts_(" want ");
                   puthex(ra); puts_(" fctiw "); puthex(b); puts_(" want "); puthex(rb); puts_("\n"); }
    bad += (a != ra) + (b != rb);
  }
}
void _start(void) {
  static const double fixed[] = {0.5, 1.5, 2.5, 3.5, -0.5, -1.5, -2.5, -3.5, 2.4999, 2.5001, 0.0, -0.0, 1e-300, -1e-300,
      4.9e-324, -4.9e-324, 1e10, -1e10, 2147483646.5, 2147483647.0, 2147483647.5, -2147483648.0, -2147483648.5,
      -2147483649.0, 4503599627370495.5, -4503599627370495.5, 4503599627370496.0, 9007199254740993.0,
      9223372036854775808.0, -9223372036854775808.0, -9223372036854777856.0, -1e19, 1e19, 1e300, -1e300};
  for (unsigned m = 0; m < 4; ++m) {
    for (unsigned i = 0; i < sizeof fixed / sizeof fixed[0]; ++i) check(fixed[i], m);
    for (i64 k = -3000; k <= 3000; ++k) { check((double)k + 0.5, m); check((double)k, m); check((double)k + 0.25, m); check((double)k + 0.75, m); }
    for (int i = 0; i < 300000; ++i) {  /* exponents 2^-4 .. 2^64, both signs, random mantissa; and k + 0.5 for big k */
      uint64_t r = rnd(); uint64_t e = 1019 + (r >> 56) % 69;
      check(from_bits((r & 0x800FFFFFFFFFFFFFull) | (e << 52)), m);
      i64 k = (i64)(rnd() >> (12 + (r & 31))); check((double)k + 0.5, m); check(-(double)k - 0.5, m);
    }
  }
  putu(cases); puts_(" cases, "); putu(bad); puts_(" failures\n");
  sys_exit(bad != 0);
}
