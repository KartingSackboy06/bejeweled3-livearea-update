/* FastDivwu without __int128 (patches/apply_vita_mulh.py, section 3) vs __int128 and vs n / d, on x86-64.
   Every d in 2..256; per d: all n near 0, near 2^32, near multiples of d up to 2^20, and 2,000,000 random n. */
#include <stdint.h>
#include <stdio.h>
static uint64_t M[257];
static uint32_t q128(uint64_t m, uint32_t n) { return (uint32_t)(((unsigned __int128)m * n) >> 64); }
static uint32_t q32(uint64_t m, uint32_t n) { return (uint32_t)(((m >> 32) * n + (((m & 0xFFFFFFFFu) * n) >> 32)) >> 32); }
static uint64_t s = 0x9E3779B97F4A7C15ull;
static uint32_t rnd(void) { s ^= s << 13; s ^= s >> 7; s ^= s << 17; return (uint32_t)(s >> 16); }
int main(void) {
  unsigned long long cases = 0, bad = 0;
  for (uint32_t d = 2; d <= 256; ++d) M[d] = ~0ull / d + 1;
  for (uint32_t d = 2; d <= 256; ++d) {
#define CHECK(n) do { uint32_t n_ = (n); uint32_t a = q32(M[d], n_); cases++; \
      if (a != q128(M[d], n_) || a != n_ / d) { if (bad++ < 5) printf("d=%u n=%u got %u\n", d, n_, a); } } while (0)
    for (uint32_t i = 0; i < 70000; ++i) { CHECK(i); CHECK(0xFFFFFFFFu - i); }
    for (uint32_t k = 1; k < (1u << 20) / d; ++k) { CHECK(k * d - 1); CHECK(k * d); }
    for (uint32_t k = 1; k < 4096; ++k) { uint64_t m = (0xFFFFFFFFull / d - k) * d; CHECK((uint32_t)m); CHECK((uint32_t)(m - 1)); }
    for (int i = 0; i < 2000000; ++i) CHECK(rnd());
  }
  printf("%llu cases, %llu failures\n", cases, bad);
  return bad != 0;
}
