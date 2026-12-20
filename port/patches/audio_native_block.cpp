// bejeweled3-vita (apply_vita_audio_native.py): native audio hot spots of the game's XAudio2 mixer.
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif
REXCVAR_DEFINE_INT32(bejeweled3_audio_native, 1, "Bejeweled3",
                     "Native XAudio2 peak meter and resampler: 0 = recompiled originals, 1 = native, 2 = both, log differences");
extern "C" REX_FUNC(sub_825E0960);  // the game's log10-style helper used for the dB level (f1 -> f1)
extern "C" REX_FUNC(sub_82864330);  // peak meter (dispatcher)
extern "C" REX_FUNC(sub_828BED70);  // voice resampler (dispatcher)
namespace {
bool g_peak_inner = false;  // set while check mode runs the original
uint32_t g_peak_calls = 0, g_peak_bad = 0;
inline uint32_t AuLoad32(uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, ::rex::memory::GuestPtr(base, a), 4);
  return __builtin_bswap32(v);
}
inline float AuLoadF(uint8_t* base, uint32_t a) {
  const uint32_t u = AuLoad32(base, a);
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}
// Largest |x| per channel over n*ch big-endian floats at src (channel = index % ch), as the original's fsel chain:
// a value replaces the running peak when (|x| - peak) >= 0 (so NaN never wins). Peaks start at 0.
void AuPeakScan(const uint8_t* src, uint32_t total, uint32_t ch, float* peak) {
  for (uint32_t c = 0; c < ch; ++c) peak[c] = 0.0f;
  uint32_t i = 0;
#if defined(__ARM_NEON)
  // One accumulator per 4 floats of a block of lcm(4, ch) floats: lane j of accumulator k is channel (4k+j) % ch.
  uint32_t block = 4;
  while (block % ch) block += 4;
  const uint32_t nacc = block / 4;  // ch <= 15 -> at most 15
  if (total >= block) {
    float32x4_t acc[15];
    for (uint32_t k = 0; k < nacc; ++k) acc[k] = vdupq_n_f32(0.0f);
    for (; i + block <= total; i += block) {
      for (uint32_t k = 0; k < nacc; ++k) {
        const uint8x16_t raw = vld1q_u8(src + 4 * (i + 4 * k));
        const float32x4_t x = vabsq_f32(vreinterpretq_f32_u8(vrev32q_u8(raw)));
        acc[k] = vbslq_f32(vcgeq_f32(x, acc[k]), x, acc[k]);
      }
    }
    float lanes[4];
    for (uint32_t k = 0; k < nacc; ++k) {
      vst1q_f32(lanes, acc[k]);
      for (uint32_t j = 0; j < 4; ++j) {
        const uint32_t c = (4 * k + j) % ch;
        if (lanes[j] >= peak[c]) peak[c] = lanes[j];
      }
    }
  }
#endif
  for (; i < total; ++i) {
    uint32_t u;
    std::memcpy(&u, src + 4 * i, 4);
    u = __builtin_bswap32(u) & 0x7FFFFFFFu;
    float x;
    std::memcpy(&x, &u, 4);
    const uint32_t c = i % ch;
    if (x >= peak[c]) peak[c] = x;
  }
}
// The meter's 11 output bytes (dest+90..+100, plus the low byte of the +100 halfword) computed natively.
void AuPeakCompute(PPCContext& ctx, uint8_t* base, uint32_t src, uint32_t n, uint32_t ch, uint8_t out[12]) {
  std::memset(out, 0, 12);
  if (!src || !ch) {
    out[10] = 0; out[11] = 0;  // +100 halfword: channel count (0 when there is no buffer)
    if (src) { out[10] = uint8_t(ch >> 8); out[11] = uint8_t(ch); }
    return;
  }
  float peak[16];
  AuPeakScan(::rex::memory::GuestPtr(base, src), n * ch, ch, peak);
  const float c29 = AuLoadF(base, 0x820E8340), c28 = AuLoadF(base, 0x820014F0);
  const float c30 = AuLoadF(base, 0x820012FC), c31 = AuLoadF(base, 0x82002C64);
  for (uint32_t c = 0; c < ch; ++c) {
    const float p = peak[c];
    uint32_t lv;
    if (!(p > c29)) lv = 0;
    else if (!(p <= c28)) lv = 31;
    else {
      ctx.f1.f64 = double(p);
      sub_825E0960(ctx, base);
      const float f0 = float(ctx.f1.f64);
      const float f13 = float(double(c30) - double(f0) * double(c31));  // fnmsubs: -(f0*c31 - c30)
      int32_t t;
      if (!(f13 == f13)) t = INT32_MIN;
      else if (f13 >= 2147483648.0f) t = INT32_MAX;
      else if (f13 <= -2147483648.0f) t = INT32_MIN;
      else t = int32_t(f13);  // fctiwz
      lv = (uint32_t(t) & 0xFFFFu) >> 1;
      lv = std::clamp<uint32_t>(lv, 1, 30);
    }
    const uint32_t bit = 5 * c;
    uint32_t idx = (bit >> 3) & 31, sh = bit & 7;
    if (idx > 8) sh += 8;
    if (idx > 8) idx = 8;
    const uint32_t o = 8 - idx;  // halfword at dest + 98 - idx -> out[o], out[o + 1]
    uint32_t hw = (uint32_t(out[o]) << 8) | out[o + 1];
    hw = (hw | (lv << sh)) & 0xFFFFu;
    out[o] = uint8_t(hw >> 8); out[o + 1] = uint8_t(hw);
  }
  out[10] = uint8_t(ch >> 8); out[11] = uint8_t(ch);
}
}  // namespace
bool Bj3PeakMeter(PPCContext& ctx, uint8_t* base) {
  const int32_t mode = REXCVAR_GET(bejeweled3_audio_native);
  if (mode <= 0 || g_peak_inner) return false;
  const uint32_t src = ctx.r4.u32, n = ctx.r5.u32, ch = ctx.r6.u32;
  const uint32_t dest = ctx.r7.u32 ? ctx.r7.u32 : ctx.r3.u32;
  if (ch > 15) return false;  // the original's 60-byte peak buffer; never seen
  const uint64_t lr = ctx.lr;
  const PPCRegister r3 = ctx.r3, r4 = ctx.r4, r5 = ctx.r5, r6 = ctx.r6, r7 = ctx.r7, f1 = ctx.f1;
  uint8_t out[12];
  AuPeakCompute(ctx, base, src, n, ch, out);
  uint8_t* const d = ::rex::memory::GuestPtr(base, dest + 90);
  if (mode == 1) {
    std::memcpy(d, out, 12);
    ctx.r3.u64 = 0;
    ctx.lr = lr;
    return true;
  }
  // Check mode: the original, then compare.
  ctx.r3 = r3; ctx.r4 = r4; ctx.r5 = r5; ctx.r6 = r6; ctx.r7 = r7; ctx.f1 = f1; ctx.lr = lr;
  g_peak_inner = true;
  sub_82864330(ctx, base);
  g_peak_inner = false;
  ++g_peak_calls;
  if (std::memcmp(d, out, 12) != 0) {
    if (++g_peak_bad <= 20) {
      auto hex = [](const uint8_t* b) {
        std::string t;
        char x[4];
        for (int i = 0; i < 12; ++i) { std::snprintf(x, sizeof(x), "%02X ", b[i]); t += x; }
        return t;
      };
      REXLOG_INFO("[audio] peak meter mismatch: src {:08X} n {} ch {}: original {}/ native {}", src, n, ch, hex(d),
                  hex(out));
    }
  }
  if (g_peak_calls % 200000 == 0)
    REXLOG_INFO("[audio] peak meter check: {} calls, {} differences", g_peak_calls, g_peak_bad);
  ctx.lr = lr;
  return true;
}
// Voice resampler sub_828BED70 (r3 out floats, r4 output frames, r5 source, r6 sample format, r7 -> 64-bit position
// {index, fraction}, r8 -> 64-bit step, r9 channels). The game uses format 2 (16-bit big-endian PCM, the path at
// 0x828BFA24; r6 picks the path with bdzf: 1 -> 8-bit, 2 -> 16-bit, 3 -> 24-bit) with 1 or 2 channels only (Vita3K
// census, c19b); other calls run the original. Per output frame and channel: s0 at index, s1 at index + 1, scale c
// (0x82018CDC), fraction f = float(frac) * 2^-32 (0x820EB4D8), out = s0*c*(1-f) + s1*c*f (the original fuses one of
// the two products into an fmadds, in a different order for mono, left and right).
// and the position advances by the step. The Cortex-A9 has no fused multiply-add: results may differ from the
// original by one rounding (~1e-7 of full scale), which rules §1.6 allows for audio.
namespace {
bool g_res_inner = false;
uint32_t g_res_calls = 0, g_res_bad = 0;
float g_res_maxdiff = 0.0f;
inline int32_t Au16(const uint8_t* p) { return int16_t(uint16_t(p[0]) << 8 | p[1]); }
inline void AuStoreF(uint8_t* p, float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  u = __builtin_bswap32(u);
  std::memcpy(p, &u, 4);
}
// Writes n*ch floats (big-endian) to out and returns the final position.
uint64_t AuResample16(uint8_t* base, uint8_t* out, uint32_t n, uint32_t src, uint64_t pos, uint64_t step, uint32_t ch) {
  const float c = AuLoadF(base, 0x82018CDC), one = AuLoadF(base, 0x820014F0), q = AuLoadF(base, 0x820EB4D8);
  const uint8_t* const s = ::rex::memory::GuestPtr(base, src);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t idx = uint32_t(pos >> 32), frac = uint32_t(pos);
    const float f = float(frac) * q, g = one - f;
    if (ch == 1) {
      const float s0 = float(Au16(s + 2 * idx)) * c, s1 = float(Au16(s + 2 * (idx + 1))) * c;
      AuStoreF(out, s0 * g + s1 * f);
      out += 4;
    } else {
      const uint8_t* p0 = s + 2 * (idx * ch);
      const uint8_t* p1 = s + 2 * ((idx + 1) * ch);
      for (uint32_t k = 0; k < ch; ++k) {
        const float s0 = float(Au16(p0 + 2 * k)) * c, s1 = float(Au16(p1 + 2 * k)) * c;
        AuStoreF(out, s0 * g + s1 * f);
        out += 4;
      }
    }
    pos += step;
  }
  return pos;
}
inline uint64_t AuLoad64(uint8_t* base, uint32_t a) { return uint64_t(AuLoad32(base, a)) << 32 | AuLoad32(base, a + 4); }
inline void AuStore64(uint8_t* base, uint32_t a, uint64_t v) {
  const uint32_t hi = __builtin_bswap32(uint32_t(v >> 32)), lo = __builtin_bswap32(uint32_t(v));
  std::memcpy(::rex::memory::GuestPtr(base, a), &hi, 4);
  std::memcpy(::rex::memory::GuestPtr(base, a + 4), &lo, 4);
}
}  // namespace
bool Bj3Resample(PPCContext& ctx, uint8_t* base) {
  const int32_t mode = REXCVAR_GET(bejeweled3_audio_native);
  if (mode <= 0 || g_res_inner) return false;
  const uint32_t fmt = ctx.r6.u32, ch = ctx.r9.u32, n = ctx.r4.u32;
  if (fmt != 2 || (ch != 1 && ch != 2)) return false;
  const uint32_t dst = ctx.r3.u32, src = ctx.r5.u32, posp = ctx.r7.u32, stepp = ctx.r8.u32;
  const uint64_t pos = AuLoad64(base, posp), step = AuLoad64(base, stepp);
  if (mode == 1) {
    if (n) AuStore64(base, posp, AuResample16(base, ::rex::memory::GuestPtr(base, dst), n, src, pos, step, ch));
    return true;
  }
  // Check mode: native into a scratch buffer, then the original, then compare.
  static thread_local std::vector<uint8_t> mine;
  mine.resize(size_t(n) * ch * 4 + 4);
  const uint64_t end = n ? AuResample16(base, mine.data(), n, src, pos, step, ch) : pos;
  const uint64_t lr = ctx.lr;
  g_res_inner = true;
  sub_828BED70(ctx, base);
  g_res_inner = false;
  ctx.lr = lr;
  ++g_res_calls;
  const uint8_t* const orig = ::rex::memory::GuestPtr(base, dst);
  float worst = 0.0f;
  for (uint32_t i = 0; i < n * ch; ++i) {
    uint32_t a, b;
    std::memcpy(&a, orig + 4 * i, 4); std::memcpy(&b, mine.data() + 4 * i, 4);
    a = __builtin_bswap32(a); b = __builtin_bswap32(b);
    float fa, fb;
    std::memcpy(&fa, &a, 4); std::memcpy(&fb, &b, 4);
    worst = std::max(worst, std::fabs(fa - fb));
  }
  g_res_maxdiff = std::max(g_res_maxdiff, worst);
  if ((worst > 1e-5f || AuLoad64(base, posp) != end) && ++g_res_bad <= 20)
    REXLOG_INFO("[audio] resampler mismatch: ch {} n {}: largest difference {:.3g}; position {:016X} vs {:016X}", ch,
                n, worst, AuLoad64(base, posp), end);
  if (g_res_calls % 200000 == 0)
    REXLOG_INFO("[audio] resampler check: {} calls, {} mismatches, largest difference {:.3g}", g_res_calls, g_res_bad,
                g_res_maxdiff);
  return true;
}
