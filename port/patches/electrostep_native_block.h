// apply_vita_electro_step.py: one update of the points of a time gem's bolt (inner loop of sub_829DB530), see there.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
namespace bejeweled3::electrostep {
inline const bool kOn = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/noelectrostep.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
inline uint32_t g_seed = 0x6C8E9CF5u;
inline uint32_t Next() {  // xorshift32 instead of the game's Mersenne Twister: only looks depend on it
  uint32_t x = g_seed;
  x ^= x << 13, x ^= x >> 17, x ^= x << 5;
  return g_seed = x;
}
inline float Rnd() { return float((Next() >> 1) % 1000000u); }
inline bool Chance(float p) { return Rnd() < p; }  // p in millionths
// The bolts are worked on in every second update: new ones and dying ones come half as often as well, so there are as many as before, a little calmer (2026-12-20:
// 55 us an update and gem, 3-5 % of core 0 in Blazing Speed). Not while a gem has none yet, nor when the gem is gone.
inline bool Rest(uint8_t* base, uint32_t effect, uint32_t gem) {
  if (!kOn || !gem || REX_LOAD_U32(effect + 464) == REX_LOAD_U32(effect + 468)) return false;
  return (REX_LOAD_U32(REX_LOAD_U32(effect + 456) + 584) & 1) != 0;
}
// bolt (92 bytes): +16 at the gem's edge, +17 a link to another time gem, +24 places[8], +56 speeds[8], +88 how many. Returns 1 when the bolt ends.
inline uint32_t Points(uint8_t* base, uint32_t bolt, double keep) {
  const int n = int(REX_LOAD_U32(bolt + 88));
  if (n <= 0 || n > 8) return 0;
  const bool link = REX_LOAD_U8(bolt + 17), high = REX_LOAD_U8(bolt + 16);
  uint32_t raw[16];
  float v[16];
  std::memcpy(raw, REX_RAW_ADDR(bolt + 24), 64);
  for (uint32_t& w : raw) w = __builtin_bswap32(w);
  std::memcpy(v, raw, 64);
  float* const pos = v;
  float* const vel = v + 8;
  const float often = link ? 50000.0f : 100000.0f;
  uint32_t end = 0;
  for (int i = 0; i < n; ++i) {
    float p = pos[i] + vel[i], s = vel[i];
    if (link || high) {
      if (std::fabs(p) >= 25.0f) s *= -0.65f;
      else if (Chance(200000.0f)) p = (Rnd() - 500000.0f) * 3.0e-5f;
      else if (Chance(often)) s += (Rnd() - 500000.0f) * 3.0e-6f;
      else if (Chance(often)) s = (Rnd() - 500000.0f) * 3.0e-6f;
      pos[i] = p, vel[i] = s;
    } else {
      if (p <= 0.0f) p = 0.0f, s = Rnd() * 1.0e-7f;
      else if (Chance(50000.0f)) s = (4.0f - p) * 0.1f + (Rnd() - 500000.0f) * 2.0e-6f;
      else if (Chance(25000.0f)) p = Rnd() * 1.8e-5f;
      else if (Chance(40000.0f)) s += (Rnd() - 500000.0f) * 5.0e-6f;
      pos[i] = p, vel[i] = s;
      if (Chance(100000.0f)) pos[i] = ((i + 1 < n ? pos[i + 1] : 0.0f) + (i > 0 ? pos[i - 1] : 0.0f) + pos[i]) * (1.0f / 3.0f);
      if (Chance(200000.0f)) {
        const int j = i - 1 + int((Next() >> 1) % 3u);
        if (j >= 0 && j < n) vel[i] += (pos[j] - pos[i]) * 0.2f;
      }
      if (Chance(100000.0f)) vel[i] = ((i + 1 < n ? vel[i + 1] : 0.0f) + (i > 0 ? vel[i - 1] : 0.0f)) * 0.5f;
    }
    if (pos[i] > 18.0f || (!(keep > 0.0) && Chance(7500.0f))) end = 1;
  }
  std::memcpy(raw, v, 64);
  for (uint32_t& w : raw) w = __builtin_bswap32(w);
  std::memcpy(REX_RAW_ADDR(bolt + 24), raw, 64);
  return end;
}
}  // namespace bejeweled3::electrostep
