// Host test of vita/rex_fma.c against glibc's fma (correctly rounded on x86-64).
//   cc -O2 -ffp-contract=off -DREX_FMA_NAME=rex_fma tests/fma_test.c vita/rex_fma.c -lm && ./a.out [millions]
// Add -DREX_FMA_NO_FAST_PATH to check the exact integer path on every input.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

double rex_fma(double, double, double);

static uint64_t s = 0x9E3779B97F4A7C15ull;
static uint64_t rnd(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return s; }
static double d(uint64_t u) { double x; memcpy(&x, &u, 8); return x; }
static uint64_t b(double x) { uint64_t u; memcpy(&u, &x, 8); return u; }

static long fails, cases;
static void check(double x, double y, double z) {
  const double want = fma(x, y, z), got = rex_fma(x, y, z);
  cases++;
  const int same = (isnan(want) && isnan(got)) || b(want) == b(got);
  if (!same && fails++ < 20)
    printf("FAIL fma(%a, %a, %a): want %a got %a\n", x, y, z, want, got);
}

// A double with a random sign and mantissa and an exponent field drawn from a chosen band.
static double rand_in(int lo, int hi) {
  const uint64_t e = (uint64_t)(lo + (int)(rnd() % (uint64_t)(hi - lo + 1)));
  return d((rnd() & 0x800FFFFFFFFFFFFFull) | (e << 52));
}
static double rand_float_like(void) {
  float f; uint32_t u = (uint32_t)rnd();
  if (((u >> 23) & 0xFF) == 0xFF) u &= ~(1u << 30);
  memcpy(&f, &u, 4); return f;
}

int main(int argc, char** argv) {
  const long n = (argc > 1 ? atol(argv[1]) : 10) * 1000000L;
  static const double sp[] = {0.0, -0.0, INFINITY, -INFINITY, NAN, 1.0, -1.0, 0x1p-1074, -0x1p-1074, 0x1p-1022,
                              0x1.fffffffffffffp1023, -0x1.fffffffffffffp1023, 0x1p-537, 0x1p511, 0x1p512, 3.0};
  const int ns = sizeof sp / sizeof sp[0];
  for (int i = 0; i < ns; i++)
    for (int j = 0; j < ns; j++)
      for (int k = 0; k < ns; k++) check(sp[i], sp[j], sp[k]);
  for (long i = 0; i < n; i++) {
    double x, y, z;
    switch (i % 8) {
      case 0: x = d(rnd()); y = d(rnd()); z = d(rnd()); break;           // anything, NaN/Inf included
      case 1: x = rand_in(900, 1150); y = rand_in(900, 1150); z = rand_in(800, 1300); break;  // everyday range
      case 2: x = rand_float_like(); y = rand_float_like(); z = rand_float_like(); break;     // the fmadds case
      case 3: x = rand_float_like(); y = rand_float_like(); z = rand_in(0, 2046); break;
      case 4: {  // near-total cancellation: z = -(x*y rounded) plus a few ulps
        x = rand_in(700, 1350); y = rand_in(700, 1350);
        z = -(x * y);
        if (isfinite(z) && z != 0) z = d(b(z) + (int64_t)(rnd() % 7) - 3);
        break;
      }
      case 5: x = rand_in(0, 60); y = rand_in(950, 1100); z = rand_in(0, 40); break;          // subnormal range
      case 6: x = rand_in(1500, 2046); y = rand_in(1000, 1100); z = rand_in(1900, 2046); break;  // overflow edge
      default: x = rand_in(1, 2046); y = rand_in(1, 2046); z = rand_in(1, 2046); break;
    }
    check(x, y, z);
  }
  printf("%ld cases, %ld failures\n", cases, fails);
  return fails != 0;
}
