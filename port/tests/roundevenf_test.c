/* roundevenf of vita/core/vita_libc_supplement.c vs glibc's, on every one of the 2^32 float bit patterns (x86-64).
   NaNs compare as "both NaN"; everything else bit for bit (signed zeros included). Round-to-nearest: all 2^32;
   the other three rounding modes: every 4096th pattern. */
#define _GNU_SOURCE
#include <fenv.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define __vita__ 1
#define roundevenf vita_roundevenf
#define creat vita_creat
#define posix_memalign vita_posix_memalign
#define timegm vita_timegm
#include "../vita/core/vita_libc_supplement.c"
#undef roundevenf
int main(void) {
  const int modes[] = {FE_TONEAREST, FE_UPWARD, FE_DOWNWARD, FE_TOWARDZERO};
  unsigned long long bad = 0;
  for (int m = 0; m < 4; ++m) {
    fesetround(modes[m]);
    uint32_t u = 0;
    do {
      float x, a, b;
      memcpy(&x, &u, 4);
      a = vita_roundevenf(x);
      b = roundevenf(x);
      uint32_t ua, ub;
      memcpy(&ua, &a, 4);
      memcpy(&ub, &b, 4);
      if (!(isnan(a) && isnan(b)) && ua != ub && bad++ < 5) printf("mode %d x=%08x got %08x want %08x\n", m, u, ua, ub);
    } while (++u != 0 && (m == 0 || (u & 0xFFF) == 0 ? 1 : (u += 0xFFF, u != 0)));
  }
  printf("%llu failures\n", bad);
  return bad != 0;
}
