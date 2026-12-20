// bejeweled3-vita (apply_vita_mixer_native.py, 2026-12-18): the sound mixer's inner loops, written with NEON.
//   sub_828B1F30  FMOD: mix a voice into its group (voice r3, dst r4, src r5, out channels r6, in channels r7, frames r8)
//   sub_828AFB28  FMOD: the same while the volume ramps (same arguments)
//   sub_8287A2D0  FMOD: low-pass filter (dsp r3, in r4, out r5, frames r6, channels r7)
//   sub_828DDDB0  FMOD: stereo mix with one gain per side (src r3, dst r4, frames r5, gains f1 f2)
//   sub_828156B0  XAudio: copy or add samples with ramping gains (parameter block r3)
//   Planar        XAudio output callback sub_82811620: 256 frames of 6 interleaved samples into 6 blocks
//   ResampleNeon  the inner loop of the voice resampler (audio_native_block.cpp), four frames at a time
// Only the layouts the game plays (stereo output, mono or stereo input) are native; anything else runs the original.
// Not bit-exact: no fused multiply-add on the Cortex-A9, and ramps are computed as start + n * step.
// Off: ux0:data/bejeweled3/nomix.txt. Check: mixcheck.txt runs both and logs differences above 1e-4.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif

#if defined(REX_RAW_ADDR)  // the resampler's file has no guest memory macros and needs only ResampleNeon
REX_EXTERN(__imp__sub_828B1F30);
REX_EXTERN(__imp__sub_828AFB28);
REX_EXTERN(__imp__sub_8287A2D0);
REX_EXTERN(__imp__sub_828DDDB0);
REX_EXTERN(__imp__sub_828156B0);
#endif
void Bj3MixReport(const char* what, uint64_t calls, uint64_t bad, float worst);

namespace bejeweled3::mixer {
inline bool Exists(const char* path) {
  if (std::FILE* f = std::fopen(path, "rb")) { std::fclose(f); return true; }
  return false;
}
inline bool On() {
  static const bool on = !Exists("ux0:data/bejeweled3/nomix.txt");
  return on;
}
inline bool CheckOn() {
  static const bool on = Exists("ux0:data/bejeweled3/mixcheck.txt");
  return on;
}

inline float LoadF(const uint8_t* p) {
  uint32_t u;
  std::memcpy(&u, p, 4);
  u = __builtin_bswap32(u);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
inline void StoreF(uint8_t* p, float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  u = __builtin_bswap32(u);
  std::memcpy(p, &u, 4);
}
// The console's 16-bit floats: no infinity, no NaN, rounding towards zero. As in the recompiled code, very small values are
// stored but read back as zero.
inline float FromHalf(uint16_t h) {
  uint32_t u = uint32_t(h & 0x8000u) << 16;
  if (h & 0x7C00u) u |= (uint32_t(h & 0x7FFFu) << 13) + 0x38000000u;
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
inline uint16_t ToHalf(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  const uint32_t a = u & 0x7FFFFFFFu;
  uint32_t r;
  if (a >= 0x47FFE000u) r = 0x7FFFu;
  else if (a < 0x38800000u) r = 0x71u - (a >> 23) > 31u ? 0 : (0x400u + ((a >> 13) & 0x3FFu)) >> (0x71u - (a >> 23));
  else r = (a - 0x38000000u) >> 13;
  return uint16_t(r | ((u >> 16) & 0x8000u));
}

#if defined(__ARM_NEON)
inline float32x4_t Swap(uint32x4_t v) { return vreinterpretq_f32_u8(vrev32q_u8(vreinterpretq_u8_u32(v))); }
inline uint32x4_t Swap(float32x4_t v) { return vreinterpretq_u32_u8(vrev32q_u8(vreinterpretq_u8_f32(v))); }
inline float32x4_t Load4(const uint8_t* p) { return vreinterpretq_f32_u8(vrev32q_u8(vld1q_u8(p))); }
inline void Store4(uint8_t* p, float32x4_t v) { vst1q_u8(p, vrev32q_u8(vreinterpretq_u8_f32(v))); }
#endif

// dst (stereo) += src (mono or stereo) * gains; gain[o][i] moves by step[o][i] every frame. Returns the end gains in gain.
template <uint32_t In, bool Ramp>
inline void MixStereo(uint8_t* dst, const uint8_t* src, uint32_t n, float gain[2][2], const float step[2][2]) {
  uint32_t k = 0;
#if defined(__ARM_NEON)
  if (n >= 4) {
    float32x4_t g[2][2], s[2][2];
    const float ramp[4] = {0.0f, 1.0f, 2.0f, 3.0f};
    const float32x4_t r = vld1q_f32(ramp);
    for (uint32_t o = 0; o < 2; ++o)
      for (uint32_t i = 0; i < In; ++i) {
        g[o][i] = vdupq_n_f32(gain[o][i]);
        if (Ramp) {
          g[o][i] = vmlaq_n_f32(g[o][i], r, step[o][i]);
          s[o][i] = vdupq_n_f32(4.0f * step[o][i]);
        }
      }
    for (; k + 4 <= n; k += 4) {
      __builtin_prefetch(src + 128);
      __builtin_prefetch(dst + 128, 1);
      float32x4_t in[2];
      if (In == 1) {
        in[0] = Load4(src);
      } else {
        const uint32x4x2_t v = vld2q_u32(reinterpret_cast<const uint32_t*>(src));
        in[0] = Swap(v.val[0]);
        in[1] = Swap(v.val[1]);
      }
      const uint32x4x2_t d = vld2q_u32(reinterpret_cast<const uint32_t*>(dst));
      uint32x4x2_t out;
      for (uint32_t o = 0; o < 2; ++o) {
        float32x4_t a = vmlaq_f32(Swap(d.val[o]), in[0], g[o][0]);
        if (In == 2) a = vmlaq_f32(a, in[1], g[o][1]);
        out.val[o] = Swap(a);
        if (Ramp)
          for (uint32_t i = 0; i < In; ++i) g[o][i] = vaddq_f32(g[o][i], s[o][i]);
      }
      vst2q_u32(reinterpret_cast<uint32_t*>(dst), out);
      src += 16 * In;
      dst += 32;
    }
  }
#endif
  for (; k < n; ++k) {
    for (uint32_t o = 0; o < 2; ++o) {
      float a = LoadF(dst + 4 * o);
      for (uint32_t i = 0; i < In; ++i) a += LoadF(src + 4 * i) * (gain[o][i] + (Ramp ? float(k) * step[o][i] : 0.0f));
      StoreF(dst + 4 * o, a);
    }
    src += 4 * In;
    dst += 8;
  }
  if (Ramp)
    for (uint32_t o = 0; o < 2; ++o)
      for (uint32_t i = 0; i < In; ++i) gain[o][i] += float(n) * step[o][i];
}
template <bool Ramp>
inline void MixStereo(uint32_t in, uint8_t* dst, const uint8_t* src, uint32_t n, float gain[2][2], const float step[2][2]) {
  if (in == 1) MixStereo<1, Ramp>(dst, src, n, gain, step);
  else MixStereo<2, Ramp>(dst, src, n, gain, step);
}

#if defined(REX_RAW_ADDR)
// The voice: +36 out channels, +38 in channels, +40 / +64 / +88 per out channel a pointer to the 16-bit target, current
// and step gains (one per in channel), +120 frames left in the ramp, +124 volume.
inline bool RampReady(uint8_t* base, uint32_t voice, uint32_t in) {
  if (int16_t(REX_LOAD_U16(voice + 36)) != 2 || int16_t(REX_LOAD_U16(voice + 38)) != int32_t(in)) return false;
  for (uint32_t o = 0; o < 2; ++o)
    if (!REX_LOAD_U32(voice + 40 + 4 * o) || !REX_LOAD_U32(voice + 64 + 4 * o) || !REX_LOAD_U32(voice + 88 + 4 * o))
      return false;
  return true;
}
inline void RampMix(uint8_t* base, uint32_t voice, uint32_t dst, uint32_t src, uint32_t in, uint32_t n) {
  float gain[2][2] = {}, step[2][2] = {};
  for (uint32_t o = 0; o < 2; ++o) {
    const uint32_t cur = REX_LOAD_U32(voice + 64 + 4 * o), inc = REX_LOAD_U32(voice + 88 + 4 * o);
    for (uint32_t i = 0; i < in; ++i) {
      gain[o][i] = FromHalf(REX_LOAD_U16(cur + 2 * i));
      step[o][i] = FromHalf(REX_LOAD_U16(inc + 2 * i));
    }
  }
  MixStereo<true>(in, REX_RAW_ADDR(dst), REX_RAW_ADDR(src), n, gain, step);
  const uint16_t left = uint16_t(REX_LOAD_U16(voice + 120) - n);
  REX_STORE_U16(voice + 120, left);
  const float volume = left ? 0.0f : LoadF(REX_RAW_ADDR(voice + 124));
  for (uint32_t o = 0; o < 2; ++o) {
    const uint32_t cur = REX_LOAD_U32(voice + 64 + 4 * o), target = REX_LOAD_U32(voice + 40 + 4 * o);
    for (uint32_t i = 0; i < in; ++i)
      REX_STORE_U16(cur + 2 * i, ToHalf(left ? gain[o][i] : volume * FromHalf(REX_LOAD_U16(target + 2 * i))));
  }
}

inline bool VoiceMix(uint8_t* base, uint32_t voice, uint32_t dst, uint32_t src, uint32_t in, uint32_t n) {
  if (!src) return true;
  const int32_t ramp = int16_t(REX_LOAD_U16(voice + 120));
  if (ramp) {
    if (!RampReady(base, voice, in)) return false;
    const uint32_t m = uint32_t(ramp) > n ? n : uint32_t(ramp);
    RampMix(base, voice, dst, src, in, m);
    n -= m;
    dst += 8 * m;
    src += 4 * in * m;
  }
  const float quiet = LoadF(REX_RAW_ADDR(0x820E8340u));
  if (!n || std::fabs(LoadF(REX_RAW_ADDR(voice + 124))) < quiet) return true;
  float gain[2][2] = {};
  const int32_t outs = int16_t(REX_LOAD_U16(voice + 36)), ins = int16_t(REX_LOAD_U16(voice + 38));
  for (int32_t o = 0; o < 2 && o < outs; ++o) {
    const uint32_t cur = REX_LOAD_U32(voice + 64 + 4 * o);
    for (int32_t i = 0; cur && i < int32_t(in) && i < ins; ++i) gain[o][i] = FromHalf(REX_LOAD_U16(cur + 2 * i));
  }
  if (in == 2 && std::fabs(gain[0][1]) < quiet && std::fabs(gain[1][0]) < quiet) gain[0][1] = gain[1][0] = 0.0f;
  MixStereo<false>(in, REX_RAW_ADDR(dst), REX_RAW_ADDR(src), n, gain, gain);
  return true;
}

// Check mode: memory the native code has changed is kept, put back, and compared after the original has run.
struct Region {
  uint32_t at = 0, count = 0;
  bool half = false;
  uint8_t before[16384], mine[16384];
};
struct Checker {
  const char* what;
  uint64_t calls = 0, bad = 0;
  float worst = 0.0f;
};
inline thread_local Region* t_region = nullptr;
inline thread_local uint32_t t_regions = 0;
inline bool Watch(uint8_t* base, uint32_t at, uint32_t count, bool half) {
  const uint32_t bytes = count * (half ? 2 : 4);
  if (t_regions == 6 || bytes > sizeof(Region::before)) return false;
  if (!t_region) t_region = new Region[6];
  Region& r = t_region[t_regions++];
  r.at = at;
  r.count = count;
  r.half = half;
  std::memcpy(r.before, REX_RAW_ADDR(at), bytes);
  return true;
}
inline void Rewind(uint8_t* base) {
  for (uint32_t k = 0; k < t_regions; ++k) {
    Region& r = t_region[k];
    const uint32_t bytes = r.count * (r.half ? 2 : 4);
    std::memcpy(r.mine, REX_RAW_ADDR(r.at), bytes);
    std::memcpy(REX_RAW_ADDR(r.at), r.before, bytes);
  }
}
inline void Compare(uint8_t* base, Checker& c) {
  float worst = 0.0f;
  for (uint32_t k = 0; k < t_regions; ++k) {
    const Region& r = t_region[k];
    for (uint32_t i = 0; i < r.count; ++i) {
      float a, b;
      if (r.half) {
        uint16_t u;
        std::memcpy(&u, r.mine + 2 * i, 2);
        a = FromHalf(__builtin_bswap16(u));
        b = FromHalf(REX_LOAD_U16(r.at + 2 * i));
        if (std::fabs(a - b) <= std::fabs(b) * 0.002f) continue;  // the last bit of a 16-bit gain
      } else {
        a = LoadF(r.mine + 4 * i);
        b = LoadF(REX_RAW_ADDR(r.at + 4 * i));
      }
      const float d = std::fabs(a - b);
      if (!(d <= worst)) worst = d;
    }
  }
  t_regions = 0;
  ++c.calls;
  if (!(worst <= c.worst)) c.worst = worst;
  if (!(worst <= 1e-4f) && ++c.bad <= 10) Bj3MixReport(c.what, c.calls, c.bad, worst);
  if (c.calls == 1 || c.calls % 20000 == 0) Bj3MixReport(c.what, c.calls, c.bad, c.worst);
}

// Check mode: how often a case comes up (first time, then every 20000).
inline void Count(const char* what, uint64_t& n) {
  if (CheckOn() && (++n == 1 || n % 20000 == 0)) Bj3MixReport(what, n, 0, 0.0f);
}

inline bool WatchVoice(uint8_t* base, uint32_t voice, uint32_t dst, uint32_t in, uint32_t n) {
  t_regions = 0;
  bool ok = Watch(base, dst, 2 * n, false);
  for (uint32_t o = 0; ok && o < 2 && int32_t(o) < int16_t(REX_LOAD_U16(voice + 36)); ++o)
    if (const uint32_t cur = REX_LOAD_U32(voice + 64 + 4 * o)) ok = Watch(base, cur, in, true);
  return ok;
}

inline bool HookVoiceMix(PPCContext& ctx, uint8_t* base) {  // sub_828B1F30
  const uint32_t voice = ctx.r3.u32, dst = ctx.r4.u32, src = ctx.r5.u32, in = ctx.r7.u32, n = ctx.r8.u32;
  if (!On() || ctx.r6.u32 != 2 || (in != 1 && in != 2)) return false;
  if (CheckOn() && src && WatchVoice(base, voice, dst, in, n)) {
    static Checker c{"voice mix"};
    const uint16_t left = REX_LOAD_U16(voice + 120);
    static uint64_t ramps = 0;
    if (left) Count("case: voice mix with a ramp", ramps);
    if (!VoiceMix(base, voice, dst, src, in, n)) return false;
    const uint16_t left_mine = REX_LOAD_U16(voice + 120);
    Rewind(base);
    REX_STORE_U16(voice + 120, left);
    __imp__sub_828B1F30(ctx, base);
    if (REX_LOAD_U16(voice + 120) != left_mine) Bj3MixReport("voice mix: ramp length", c.calls, ++c.bad, 0.0f);
    Compare(base, c);
    return true;
  }
  if (!VoiceMix(base, voice, dst, src, in, n)) return false;
  ctx.r3.u64 = 0;
  return true;
}

inline bool HookRampMix(PPCContext& ctx, uint8_t* base) {  // sub_828AFB28
  const uint32_t voice = ctx.r3.u32, in = ctx.r7.u32;
  if (!On() || CheckOn() || ctx.r6.u32 != 2 || (in != 1 && in != 2) || !RampReady(base, voice, in)) return false;
  RampMix(base, voice, ctx.r4.u32, ctx.r5.u32, in, ctx.r8.u32);
  ctx.r3.u64 = 0;
  return true;
}

// y = (x +- tiny) * a + y2 * b2 + y1 * b1; the tiny value changes sign every frame and is shared by all filters.
inline void LowPass(uint8_t* base, uint32_t dsp, uint32_t in, uint32_t out, uint32_t n, uint32_t ch) {
  constexpr uint32_t kTiny = 0x82AFCFA8u;
  const float a = LoadF(REX_RAW_ADDR(dsp + 452)), b1 = LoadF(REX_RAW_ADDR(dsp + 456)), b2 = LoadF(REX_RAW_ADDR(dsp + 460));
  float tiny = LoadF(REX_RAW_ADDR(kTiny));
  const uint8_t* s = REX_RAW_ADDR(in);
  uint8_t* d = REX_RAW_ADDR(out);
  float y1[2] = {}, y2[2] = {};
  for (uint32_t c = 0; c < ch; ++c) {
    y1[c] = LoadF(REX_RAW_ADDR(dsp + 324 + 8 * c));
    y2[c] = LoadF(REX_RAW_ADDR(dsp + 328 + 8 * c));
  }
  if (ch == 1) {
    float p = y1[0], q = y2[0];
    for (uint32_t k = 0; k < n; ++k) {
      const float y = (LoadF(s + 4 * k) + tiny) * a + q * b2 + p * b1;
      StoreF(d + 4 * k, y);
      q = p;
      p = y;
      tiny = -tiny;
    }
    y1[0] = p;
    y2[0] = q;
  } else {
#if defined(__ARM_NEON)
    float32x2_t p = vld1_f32(y1), q = vld1_f32(y2), t = vdup_n_f32(tiny);
    const float32x2_t va = vdup_n_f32(a), vb1 = vdup_n_f32(b1), vb2 = vdup_n_f32(b2);
    for (uint32_t k = 0; k < n; ++k) {
      const float32x2_t x = vreinterpret_f32_u8(vrev32_u8(vld1_u8(s + 8 * k)));
      const float32x2_t y = vmla_f32(vmla_f32(vmul_f32(q, vb2), vadd_f32(x, t), va), p, vb1);
      vst1_u8(d + 8 * k, vrev32_u8(vreinterpret_u8_f32(y)));
      q = p;
      p = y;
      t = vneg_f32(t);
    }
    vst1_f32(y1, p);
    vst1_f32(y2, q);
    tiny = vget_lane_f32(t, 0);
#else
    for (uint32_t k = 0; k < n; ++k) {
      for (uint32_t c = 0; c < 2; ++c) {
        const float y = (LoadF(s + 8 * k + 4 * c) + tiny) * a + y2[c] * b2 + y1[c] * b1;
        StoreF(d + 8 * k + 4 * c, y);
        y2[c] = y1[c];
        y1[c] = y;
      }
      tiny = -tiny;
    }
#endif
  }
  for (uint32_t c = 0; c < ch; ++c) {
    StoreF(REX_RAW_ADDR(dsp + 324 + 8 * c), y1[c]);
    StoreF(REX_RAW_ADDR(dsp + 328 + 8 * c), y2[c]);
  }
  StoreF(REX_RAW_ADDR(kTiny), tiny);
}

inline bool HookLowPass(PPCContext& ctx, uint8_t* base) {  // sub_8287A2D0
  if (!On()) return false;
  const uint32_t dsp = ctx.r3.u32, in = ctx.r4.u32, out = ctx.r5.u32, n = ctx.r6.u32, ch = ctx.r7.u32;
  static uint64_t cases[6];
  if (!in || !n) return false;
  if (ch != 1 && ch != 2) { Count("case: low pass, more than 2 channels", cases[0]); return false; }
  const uint32_t all = (1u << ch) - 1, used = REX_LOAD_U32(dsp + 36) & all;
  auto f = [&](uint32_t o) { return LoadF(REX_RAW_ADDR(dsp + o)); };
  // New settings: the original works out the factors.
  if (f(308) != f(312) || f(316) != f(320)) { Count("case: low pass, new settings", cases[1]); return false; }
  if (!used) { Count("case: low pass, no channel filtered (copy)", cases[2]); return false; }
  if (f(452) == 0.0f) { Count("case: low pass, closed (silence)", cases[3]); return false; }
  if (used != all) { Count("case: low pass, some channels filtered", cases[4]); return false; }
  t_regions = 0;
  if (CheckOn() && Watch(base, out, n * ch, false) && Watch(base, dsp + 324, 2 * ch, false) &&
      Watch(base, 0x82AFCFA8u, 1, false)) {
    static Checker c{"low pass"};
    LowPass(base, dsp, in, out, n, ch);
    Rewind(base);
    __imp__sub_8287A2D0(ctx, base);
    Compare(base, c);
    return true;
  }
  LowPass(base, dsp, in, out, n, ch);
  ctx.r3.u64 = 0;
  return true;
}

inline bool HookStereoAdd(PPCContext& ctx, uint8_t* base) {  // sub_828DDDB0
  if (!On() || CheckOn()) return false;
  float gain[2][2] = {{float(ctx.f1.f64), 0.0f}, {0.0f, float(ctx.f2.f64)}};
  MixStereo<2, false>(REX_RAW_ADDR(ctx.r4.u32), REX_RAW_ADDR(ctx.r3.u32), ctx.r5.u32, gain, gain);
  return true;
}

// dst[i] = (add ? dst[i] : 0) + src[i] * gain[i % 4]; gain += step after every four samples.
inline void GainCopy(uint8_t* dst, const uint8_t* src, uint32_t n, bool add, float gain[4], const float step[4]) {
  uint32_t k = 0;
#if defined(__ARM_NEON)
  float32x4_t g = vld1q_f32(gain);
  const float32x4_t s = vld1q_f32(step);
  for (; k + 4 <= n; k += 4) {
    if ((k & 15) == 0) {
      __builtin_prefetch(src + 4 * k + 128);
      __builtin_prefetch(dst + 4 * k + 128, 1);
    }
    const float32x4_t x = Load4(src + 4 * k);
    Store4(dst + 4 * k, add ? vmlaq_f32(Load4(dst + 4 * k), x, g) : vmulq_f32(x, g));
    g = vaddq_f32(g, s);
  }
  vst1q_f32(gain, g);
#endif
  for (; k < n; ++k) {
    const float y = LoadF(src + 4 * k) * gain[k & 3];
    StoreF(dst + 4 * k, add ? LoadF(dst + 4 * k) + y : y);
    gain[k & 3] += step[k & 3];
  }
}

inline bool HookGainCopy(PPCContext& ctx, uint8_t* base) {  // sub_828156B0
  if (!On()) return false;
  const uint32_t p = ctx.r3.u32;
  const uint32_t src = REX_LOAD_U32(p), dst = REX_LOAD_U32(p + 4), m = REX_LOAD_U32(p + 8), d = REX_LOAD_U32(p + 12);
  const uint32_t n = REX_LOAD_U32(p + 20), ch = REX_LOAD_U32(p + 24);
  const bool add = REX_LOAD_U32(p + 32) != 0, single = REX_LOAD_U32(p + 36) != 0 || ch == 1;
  if (!single && ch != 2 && ch != 4) return false;
  auto f = [&](uint32_t a, uint32_t i) { return LoadF(REX_RAW_ADDR(a + 4 * i)); };
  float gain[4], step[4] = {};
  if (single) {
    const float g = f(m, 0), s = d ? f(d, 0) : 0.0f;
    for (uint32_t i = 0; i < 4; ++i) { gain[i] = g + float(i) * s; step[i] = 4.0f * s; }
  } else if (ch == 2) {
    for (uint32_t i = 0; i < 2; ++i) {
      const float g = f(m, 3 * i), s = d ? f(d, 3 * i) : 0.0f;
      gain[i] = g;
      gain[i + 2] = g + s;
      step[i] = step[i + 2] = 2.0f * s;
    }
  } else {
    for (uint32_t i = 0; i < 4; ++i) { gain[i] = f(m, 5 * i); step[i] = d ? f(d, 5 * i) : 0.0f; }
  }
  t_regions = 0;
  if (CheckOn() && Watch(base, src, n, false) && Watch(base, dst, n, false)) {
    static Checker c{"gain copy"}, raced{"gain copy: source written by another thread during the check"};
    GainCopy(REX_RAW_ADDR(dst), REX_RAW_ADDR(src), n, add, gain, step);
    const Region& d = t_region[1];
    std::memcpy(t_region[1].mine, REX_RAW_ADDR(dst), n * 4);
    std::memcpy(REX_RAW_ADDR(dst), d.before, n * 4);
    __imp__sub_828156B0(ctx, base);
    const bool in_place = src < dst + 4 * n && dst < src + 4 * n;
    const bool changed = !in_place && std::memcmp(t_region[0].before, REX_RAW_ADDR(src), n * 4) != 0;
    t_region[0].count = 0;  // only an input
    if (changed) {
      t_regions = 0;
      if (++raced.calls <= 10 || raced.calls % 100 == 0) Bj3MixReport(raced.what, raced.calls, 0, 0.0f);
      return true;
    }
    Compare(base, c);
    return true;
  }
  GainCopy(REX_RAW_ADDR(dst), REX_RAW_ADDR(src), n, add, gain, step);
  return true;
}


// The loop of sub_82811620: to[c * 256 + i] = from[i * 6 + c]. The samples keep their byte order.
inline bool Planar(uint8_t* base, uint32_t from, uint32_t to) {
  if (!On()) return false;
  const uint32_t* s = reinterpret_cast<const uint32_t*>(REX_RAW_ADDR(from));
  uint32_t* d = reinterpret_cast<uint32_t*>(REX_RAW_ADDR(to));
  for (uint32_t i = 0; i < 256; ++i, s += 6, ++d) {
    const uint32_t a = s[0], b = s[1], c = s[2], e = s[3], f = s[4], g = s[5];
    d[0] = a; d[256] = b; d[512] = c; d[768] = e; d[1024] = f; d[1280] = g;
  }
  return true;
}
#endif  // REX_RAW_ADDR

// 16-bit big-endian samples, linear interpolation; position and step are 32.32 fixed point. Does a multiple of four
// frames, advances out and pos, and returns how many frames it has written.
inline uint32_t ResampleNeon(uint8_t*& out, uint32_t n, const uint8_t* s, uint64_t& pos, uint64_t step, uint32_t ch,
                             float scale) {
  uint32_t k = 0;
#if defined(__ARM_NEON)
  if (!On() || n < 4) return 0;
  uint32_t first[4];
  for (uint32_t i = 0; i < 4; ++i) first[i] = uint32_t(pos + i * step);
  uint32x4_t frac = vld1q_u32(first);
  const uint32x4_t frac_step = vdupq_n_u32(uint32_t(4 * step));
  const float32x4_t vscale = vdupq_n_f32(scale);
  for (; k + 4 <= n; k += 4) {
    const float32x4_t f = vcvtq_n_f32_u32(frac, 32);
    frac = vaddq_u32(frac, frac_step);
    if (ch == 1) {
      uint32_t w[4];
      for (uint32_t i = 0; i < 4; ++i) {
        std::memcpy(&w[i], s + 2 * uint32_t(pos >> 32), 4);  // this sample and the next
        pos += step;
      }
      const int16x8_t v = vreinterpretq_s16_u8(vrev16q_u8(vreinterpretq_u8_u32(vld1q_u32(w))));
      const int16x4x2_t u = vuzp_s16(vget_low_s16(v), vget_high_s16(v));
      const float32x4_t s0 = vcvtq_f32_s32(vmovl_s16(u.val[0]));
      const float32x4_t ds = vcvtq_f32_s32(vsubl_s16(u.val[1], u.val[0]));
      Store4(out, vmulq_f32(vmlaq_f32(s0, ds, f), vscale));
      out += 16;
    } else {
      const float32x4x2_t ff = vzipq_f32(f, f);
      for (uint32_t h = 0; h < 2; ++h) {
        const uint8x8_t a = vld1_u8(s + 4 * uint32_t(pos >> 32));  // left, right, next left, next right
        pos += step;
        const uint8x8_t b = vld1_u8(s + 4 * uint32_t(pos >> 32));
        pos += step;
        const uint32x2x2_t t = vtrn_u32(vreinterpret_u32_u8(vrev16_u8(a)), vreinterpret_u32_u8(vrev16_u8(b)));
        const int16x4_t x0 = vreinterpret_s16_u32(t.val[0]), x1 = vreinterpret_s16_u32(t.val[1]);
        const float32x4_t s0 = vcvtq_f32_s32(vmovl_s16(x0)), ds = vcvtq_f32_s32(vsubl_s16(x1, x0));
        Store4(out, vmulq_f32(vmlaq_f32(s0, ds, ff.val[h]), vscale));
        out += 16;
      }
    }
  }
#endif
  return k;
}
}  // namespace bejeweled3::mixer
