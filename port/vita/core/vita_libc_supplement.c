/*
 * What VitaSDK's newlib declares but its libc.a does not define (as switch_libc_supplement.c does for libnx).
 *
 *   posix_memalign  declared in stdlib.h; libc.a has memalign and aligned_alloc only (checked with nm).
 *   timegm          not in newlib at all (stfs_xbox.h declares it, as for the Switch).
 *   creat           not in libc.a (filesystem_posix.cpp; switch_libc_supplement.c has the same one).
 *   roundevenf      not in libc.a; the generated game code calls it (sub_822FF4E8, vrfin). Integer-only, so the
 *                   FPU rounding mode the game sets does not matter; equal to glibc's on all 2^32 inputs
 *                   (port/tests/roundevenf_test.c).
 */
#if defined(__vita__)

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <string.h>
#include <malloc.h>
#include <stddef.h>
#include <stdlib.h>
#include <time.h>

int posix_memalign(void** out, size_t alignment, size_t size) {
  if (!out || alignment < sizeof(void*) || (alignment & (alignment - 1)) != 0) {
    return EINVAL;
  }
  void* p = memalign(alignment, size ? size : 1);
  if (!p) {
    return ENOMEM;
  }
  *out = p;
  return 0;
}

/* timegm: not in newlib. UTC broken-down time to seconds since 1970, fields normalised as mktime would (days from the
 * civil date: Howard Hinnant's algorithm). */
time_t timegm(struct tm* tm) {
  if (!tm) {
    errno = EINVAL;
    return (time_t)-1;
  }
  long long year = (long long)tm->tm_year + 1900;
  long long mon = tm->tm_mon;
  year += mon / 12;
  mon %= 12;
  if (mon < 0) {
    mon += 12;
    year -= 1;
  }
  const long long m = mon + 1; /* 1..12 */
  const long long y = m <= 2 ? year - 1 : year;
  const long long era = (y >= 0 ? y : y - 399) / 400;
  const long long yoe = y - era * 400;
  const long long doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + tm->tm_mday - 1;
  const long long doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  const long long days = era * 146097 + doe - 719468;
  return (time_t)(days * 86400LL + (long long)tm->tm_hour * 3600LL + (long long)tm->tm_min * 60LL + tm->tm_sec);
}

int creat(const char* path, mode_t mode) {
  return open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
}

/* Round to the nearest integer, ties to even, whatever the current rounding mode. */
float roundevenf(float x) {
  uint32_t u;
  memcpy(&u, &x, sizeof(u));
  const uint32_t e = (u >> 23) & 0xFFu;
  if (e >= 127u + 23u)                 /* |x| >= 2^23: already an integer; inf; NaN (quietened, as glibc) */
    return e == 0xFFu ? x + x : x;
  if (e < 126u) {                      /* |x| < 0.5: a zero of x's sign */
    u &= 0x80000000u;
  } else if (e == 126u) {              /* 0.5 <= |x| < 1: 0.5 goes to 0 (even), the rest to 1 */
    u = (u & 0x80000000u) | (((u & 0x7FFFFFFFu) == 0x3F000000u) ? 0u : 0x3F800000u);
  } else {                             /* 1 <= |x| < 2^23: one = the units bit, below it the fraction */
    const uint32_t one = 1u << (127u + 23u - e), frac = u & (one - 1u), half = one >> 1;
    /* At e = 127 the units bit is the implicit one; u & one is then the exponent's low bit, 1 = odd, as 1 is. */
    if (frac > half || (frac == half && (u & one)))
      u += one;                        /* a carry into the exponent is the right result (1.5 -> 2.0) */
    u &= ~(one - 1u);
  }
  memcpy(&x, &u, sizeof(x));
  return x;
}

#endif /* __vita__ */
