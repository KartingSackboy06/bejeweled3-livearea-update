// bejeweled3-vita (apply_vita_curvedval_native.py, 2026-12-18): native PopCap CurvedVal evaluation.
//   sub_82420BD8 GetOutVal(cv): in = GetInVal(cv); out = Curve(cv, in); cv+64 = out; returns out (f1)
//   sub_8241DFB0 GetInVal(cv)   sub_82420720 Curve(cv, in)
// Bit-exact by construction: the same operations in the same order with the generated code's own arithmetic macros
// (REX_FMULS, REX_FSUBS, REX_FMA_EXACT, rex::ppc::fctiwz, REX_CVT_I64_F64). The game's sin (825DD678), cos (825DD758),
// fmod (825DD838, non-finite operands only), table builder (824205C0, only when the definition changed) and the spline
// builder (8241F088, first use) are still called. 2026-12-21: the spline (8241F2F0 + 8241DCC8, table mode with cv+100 set)
// is native too; off: ux0:data/bejeweled3/nospline.txt (the whole curve then falls back to the recompiled body).
// Off: ux0:data/bejeweled3/nocv.txt. Check: ux0:data/bejeweled3/cvcheck.txt runs the recompiled function after the
// native one and compares the result bits (and cv+64); "[cvcheck]" log line every 65536 calls.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(sub_825DD678);  // sin
REX_EXTERN(sub_825DD758);  // cos
REX_EXTERN(sub_825DD838);  // fmod
REX_EXTERN(sub_824205C0);  // table mode: build the table if needed
REX_EXTERN(sub_8241F088);  // spline: build on first use
REX_EXTERN(__imp__sub_82420BD8);
REX_EXTERN(__imp__sub_8241DFB0);
REX_EXTERN(__imp__sub_82420720);
void Bj3CurvedValCheckReport(uint64_t calls, uint64_t bad, uint32_t first_mode, uint32_t first_cv, uint64_t want,
                             uint64_t got);  // bejeweled3_frame_hooks.cpp

namespace bejeweled3::cv {

inline int Mode() {  // 0 off, 1 on, 2 check (the PC check build reads the same switch files, relative to its folder)
  static const int m = [] {
    if (FILE* f = std::fopen("ux0:data/bejeweled3/nocv.txt", "rb")) { std::fclose(f); return 0; }
    if (FILE* f = std::fopen("ux0:data/bejeweled3/cvcheck.txt", "rb")) { std::fclose(f); return 2; }
    return 1;
  }();
  return m;
}
inline bool SplineOn() {
  static const bool on = [] {
    if (FILE* f = std::fopen("ux0:data/bejeweled3/nospline.txt", "rb")) { std::fclose(f); return false; }
    return true;
  }();
  return on;
}

inline double D(uint8_t* base, uint32_t a) { const uint64_t v = REX_LOAD_U64(a); double d; std::memcpy(&d, &v, 8); return d; }
inline double F(uint8_t* base, uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return double(f); }
inline double K(uint64_t bits) { double d; std::memcpy(&d, &bits, 8); return d; }
inline uint64_t Bits(double d) { uint64_t v; std::memcpy(&v, &d, 8); return v; }

constexpr uint64_t kHalfPi = 0x3FF921F9F01B866Eull, kPi = 0x400921F9F01B866Eull, kTwoPi = 0x401921F9F01B866Eull;
constexpr uint64_t kOne = 0x3FF0000000000000ull, kTwo = 0x4000000000000000ull, kHalf = 0x3FE0000000000000ull;

// A guest call on a fresh frame below the current stack pointer (the original functions had their own frame here).
struct GuestFrame {
  PPCContext& ctx; uint8_t* base; uint32_t sp0; uint64_t lr0;
  GuestFrame(PPCContext& c, uint8_t* b) : ctx(c), base(b), sp0(c.r1.u32), lr0(c.lr) {
    const uint32_t f = sp0 - 128;
    REX_STORE_U32(f, sp0);
    ctx.r1.u32 = f;
  }
  ~GuestFrame() { ctx.r1.u32 = sp0; ctx.lr = lr0; }
};

inline double Sin(PPCContext& ctx, uint8_t* base, double x) {
  GuestFrame g(ctx, base); ctx.f1.f64 = x; ctx.lr = 0x82420A84u; sub_825DD678(ctx, base); return ctx.f1.f64;
}
inline double Cos(PPCContext& ctx, uint8_t* base, double x) {
  GuestFrame g(ctx, base); ctx.f1.f64 = x; ctx.lr = 0x82420A18u; sub_825DD758(ctx, base); return ctx.f1.f64;
}
inline double Fmod(PPCContext& ctx, uint8_t* base, double x, double y) {
  if (std::isfinite(x) && std::isfinite(y) && y != 0.0) return std::fmod(x, y);  // exact for finite operands
  GuestFrame g(ctx, base); ctx.f1.f64 = x; ctx.f2.f64 = y; ctx.lr = 0x8241E094u; sub_825DD838(ctx, base);
  return ctx.f1.f64;
}

double OutVal(PPCContext& ctx, uint8_t* base, uint32_t cv);
double InVal(PPCContext& ctx, uint8_t* base, uint32_t cv);

// sub_824205C0: the game rebuilds the table only when the definition (cv+32) has a new version (its first word, noted in
// cv+36); otherwise it does nothing.
inline void TableRefresh(PPCContext& ctx, uint8_t* base, uint32_t cv) {
  const uint32_t def = REX_LOAD_U32(cv + 32);
  if (!def || REX_LOAD_U32(def) == REX_LOAD_U32(cv + 36)) return;
  GuestFrame g(ctx, base); ctx.r3.u64 = cv; ctx.lr = 0x8242076Cu; sub_824205C0(ctx, base);
}

// sub_8241F2F0 with sub_8241DCC8: the spline at table+1024. +0/+4 points (12 bytes: x, y, ...), +16/+20 segments (4 floats),
// +32 built (the game's 8241F088 builds it on first use). Segment i holds for t below point i+1's x (Newton form).
inline double Spline(PPCContext& ctx, uint8_t* base, uint32_t sp, double t) {
  if (!REX_LOAD_U8(sp + 32)) {
    GuestFrame g(ctx, base); ctx.r3.u64 = sp; ctx.f1.f64 = t; ctx.lr = 0x8241F31Cu; sub_8241F088(ctx, base);
    if ((ctx.r3.u32 & 0xFF) == 0) return 0.0;
    REX_STORE_U8(sp + 32, 1);
  }
  const uint32_t pts = REX_LOAD_U32(sp + 0), segs = REX_LOAD_U32(sp + 16);
  const int32_t n = int32_t(REX_LOAD_U32(sp + 20) - segs) >> 4;
  if (n != 0) {
    uint32_t i = 0;
    do {
      const uint32_t p = pts + 12u * i;
      if (t < F(base, p + 12)) {
        const double d0 = double(float(t - F(base, p))), d1 = double(float(t - F(base, p + 12)));
        const uint32_t c = segs + 16u * i;
        double v = F(base, c), k = double(1.0f);
        k = REX_FMULS(d0, k); v = double(float(REX_FMA_EXACT(F(base, c + 4), k, v)));
        k = REX_FMULS(d0, k); v = double(float(REX_FMA_EXACT(F(base, c + 8), k, v)));
        k = REX_FMULS(d1, k); v = double(float(REX_FMA_EXACT(F(base, c + 12), k, v)));
        return v;
      }
    } while (++i < uint32_t(n));
  }
  const uint32_t first = REX_LOAD_U32(sp + 0);
  const int32_t m = int32_t(REX_LOAD_U32(sp + 4) - first) / 12;  // past the last segment: the last point's y
  return F(base, first + uint32_t(m) * 12u - 8u);
}

// sub_82420720: the curve. fallback = true when the recompiled body must run instead (nothing done yet).
inline double Curve(PPCContext& ctx, uint8_t* base, uint32_t cv, double in, bool& fallback) {
  fallback = false;
  const uint32_t kind = REX_LOAD_U32(cv + 4);
  const int32_t pm = int32_t(REX_LOAD_U32(cv + 0));  // 2 = ping-pong
  const double inMin = D(base, cv + 80), inMax = D(base, cv + 88);
  if (kind < 2) {  // linear
    if (pm == 2) {
      const double half = (inMax - inMin) * K(kHalf);
      const double outMin = D(base, cv + 16), outMax = D(base, cv + 24);
      const double range = inMax - inMin;
      if ((in - inMin) > half) {
        const double t = (in - inMin) / range;
        double f0 = K(kOne) - t;
        f0 = f0 * (outMax - outMin);
        return REX_FMA_EXACT(f0, K(kTwo), outMin);
      }
      double f13 = (in - inMin) / range;
      f13 = f13 * (outMax - outMin);
      return REX_FMA_EXACT(f13, K(kTwo), outMin);
    }
    if (inMin == inMax) return D(base, cv + 16);
    const double outMin = D(base, cv + 16);
    const double t = (in - inMin) / (inMax - inMin);
    return REX_FMA_EXACT(t, D(base, cv + 24) - outMin, outMin);
  }
  if (kind == 2) {
    double x = ((in - inMin) / (inMax - inMin)) * K(kHalfPi);
    if (pm == 2) x = x * K(kTwo);
    if (x > K(kHalfPi)) x = K(kPi) - x;
    const double outMin = D(base, cv + 16);
    const double c = Cos(ctx, base, x);
    const double span = D(base, cv + 24) - outMin;
    return REX_FMA_EXACT(K(kOne) - c, span, outMin);
  }
  if (kind == 3) {
    double x = ((in - inMin) / (inMax - inMin)) * K(kHalfPi);
    if (pm == 2) x = x * K(kTwo);
    const double s = double(float(Sin(ctx, base, double(float(x)))));
    const double outMin = D(base, cv + 16);
    return REX_FMA_EXACT(D(base, cv + 24) - outMin, s, outMin);
  }
  if (kind == 4) {
    double x = ((in - inMin) / (inMax - inMin)) * K(kPi);
    if (pm == 2) x = x * K(kTwo);
    const double outMin = D(base, cv + 16);
    const double c = Cos(ctx, base, x);
    const double span = D(base, cv + 24) - outMin;
    return REX_FMA_EXACT((K(kOne) - c) * K(kHalf), span, outMin);
  }
  if (kind == 5) {
    double x = ((in - inMin) / (inMax - inMin)) * K(kPi);
    if (pm == 2) x = x * K(kTwo);
    if (x > K(kPi)) x = K(kTwoPi) - x;
    const bool first = x < K(kHalfPi);
    const double s = double(float(Sin(ctx, base, double(float(x)))));
    const double outMin = D(base, cv + 16), span = D(base, cv + 24) - outMin;
    if (first) return REX_FMA_EXACT(span, s * K(kHalf), outMin);
    return REX_FMA_EXACT((K(kTwo) - s) * K(kHalf), span, outMin);
  }
  if (kind != 6) return D(base, cv + 16);
  // table mode
  if (!SplineOn() && REX_LOAD_U8(cv + 100)) { fallback = true; return 0.0; }  // switch: the spline in the recompiled body
  TableRefresh(ctx, base, cv);
  const uint32_t table = REX_LOAD_U32(cv + 56);
  if (!table) return 0.0;
  const double inMin6 = D(base, cv + 80), inMax6 = D(base, cv + 88);
  if ((inMax6 - inMin6) == 0.0) return 0.0;
  const double one = double(1.0f);
  double t = double(float((in - inMin6) / (inMax6 - inMin6)));
  if (t < one) t = double(float((in - D(base, cv + 80)) / (inMax6 - D(base, cv + 80))));
  else t = one;
  if (int32_t(REX_LOAD_U32(cv + 0)) == 2) {
    if (t > double(0.5f)) t = REX_FMULS(REX_FSUBS(one, t), double(2.0f));
    else t = REX_FMULS(t, double(2.0f));
  }
  if (REX_LOAD_U8(cv + 100)) {  // spline (read after the refresh, as the game does)
    const double lo = D(base, cv + 16), hi = D(base, cv + 24);
    const double v = REX_FMA_EXACT(Spline(ctx, base, table + 1024, t), hi - lo, lo);
    if (REX_LOAD_U8(cv + 96)) return v;
    if (lo < hi) {
      const double a = v > lo ? v : lo;
      if (!(a < hi)) return hi;
      return v > lo ? v : lo;
    }
    const double a = v < lo ? v : lo;
    if (!(a > hi)) return hi;
    return v < lo ? v : lo;
  }
  const double scaled = REX_FMULS(t, double(255.0f));
  const int32_t idx = int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(scaled))));
  const double outMin = D(base, cv + 16);
  const double span = D(base, cv + 24) - outMin;
  if (idx == 255) return REX_FMA_EXACT(span, F(base, table + 1020), outMin);
  const uint32_t at = uint32_t(idx) * 4u + table;
  const double hi = F(base, at + 4), lo = F(base, at);
  const double fi = double(float(REX_CVT_I64_F64(int64_t(idx))));
  const double frac = REX_FSUBS(scaled, fi);
  const double inv = REX_FSUBS(one, frac);
  const double mix = double(float(REX_FMA_EXACT(inv, lo, REX_FMULS(hi, frac))));
  return REX_FMA_EXACT(mix, span, outMin);
}

// sub_8241DFB0
inline double InVal(PPCContext& ctx, uint8_t* base, uint32_t cv) {
  double v = D(base, cv + 112);
  const uint32_t linked = REX_LOAD_U32(cv + 52);
  if (linked) {
    v = REX_LOAD_U8(linked + 98) ? OutVal(ctx, base, linked) : InVal(ctx, base, linked);
  } else if (const uint32_t src = REX_LOAD_U32(cv + 48)) {
    v = REX_LOAD_U8(src + 26) ? F(base, src + 4) : F(base, src + 20);
  } else if (REX_LOAD_U8(cv + 101)) {
    if (const uint32_t tick = REX_LOAD_U32(cv + 44)) {
      const int32_t dt = int32_t(REX_LOAD_U32(tick) - REX_LOAD_U32(cv + 40));
      v = REX_FMA_EXACT(REX_CVT_I64_F64(int64_t(dt)), D(base, cv + 8), D(base, cv + 80));
    }
    const int32_t pm = int32_t(REX_LOAD_U32(cv + 0));
    if (pm == 1 || pm == 2) {
      const double inMin = D(base, cv + 80);
      v = Fmod(ctx, base, v - inMin, D(base, cv + 88) - inMin);
      v = v + D(base, cv + 80);
    } else {
      const double inMax = D(base, cv + 88);
      if (!(v < inMax)) v = inMax;
    }
  }
  if (int32_t(REX_LOAD_U32(cv + 0)) != 2) return v;
  const double inMin = D(base, cv + 80), inMax = D(base, cv + 88);
  double t = double(float((v - inMin) / (inMax - inMin)));
  const double span = inMax - D(base, cv + 80);
  double k;
  if (t > K(kHalf)) { t = K(kOne) - t; k = K(kTwo); } else { k = K(kTwo); }
  return REX_FMA_EXACT(span * t, k, D(base, cv + 80));
}

// sub_82420BD8
inline double OutVal(PPCContext& ctx, uint8_t* base, uint32_t cv) {
  const double in = InVal(ctx, base, cv);
  bool fallback;
  double out = Curve(ctx, base, cv, in, fallback);
  if (fallback) {
    GuestFrame g(ctx, base);
    ctx.r3.u64 = cv; ctx.f1.f64 = in; ctx.lr = 0x82420BF8u;
    __imp__sub_82420720(ctx, base);
    out = ctx.f1.f64;
  }
  const uint64_t b = Bits(out);
  REX_STORE_U64(cv + 64, b);
  return out;
}

inline uint64_t g_calls = 0, g_bad = 0;
inline void Check(PPCContext& ctx, uint8_t* base, uint32_t cv, uint64_t got, uint64_t want) {
  ++g_calls;
  if (got != want) {
    static uint32_t first_cv = 0, first_mode = 0; static uint64_t fw = 0, fg = 0;
    if (!g_bad++) { first_cv = cv; first_mode = REX_LOAD_U32(cv + 4) | (REX_LOAD_U32(cv) << 8); fw = want; fg = got; }
    if (g_bad <= 4) Bj3CurvedValCheckReport(g_calls, g_bad, REX_LOAD_U32(cv + 4) | (REX_LOAD_U32(cv) << 8), cv, want, got);
  }
  if ((g_calls & 0xFFFF) == 0) Bj3CurvedValCheckReport(g_calls, g_bad, 0, 0, 0, 0);
}

// Hooks at the top of the generated hot copies: true = done (the recompiled body is skipped).
inline bool HookOutVal(PPCContext& ctx, uint8_t* base) {
  const int m = Mode();
  if (!m) return false;
  const uint32_t cv = ctx.r3.u32;
  if (m == 2) {
    const uint64_t got = Bits(OutVal(ctx, base, cv));
    ctx.r3.u64 = cv;
    __imp__sub_82420BD8(ctx, base);
    Check(ctx, base, cv, got, Bits(ctx.f1.f64));
    return true;
  }
  ctx.f1.f64 = OutVal(ctx, base, cv);
  return true;
}
inline bool HookInVal(PPCContext& ctx, uint8_t* base) {
  const int m = Mode();
  if (!m) return false;
  const uint32_t cv = ctx.r3.u32;
  if (m == 2) {
    const uint64_t got = Bits(InVal(ctx, base, cv));
    ctx.r3.u64 = cv;
    __imp__sub_8241DFB0(ctx, base);
    Check(ctx, base, cv, got, Bits(ctx.f1.f64));
    return true;
  }
  ctx.f1.f64 = InVal(ctx, base, cv);
  return true;
}
inline bool HookCurve(PPCContext& ctx, uint8_t* base) {
  const int m = Mode();
  if (!m) return false;
  const uint32_t cv = ctx.r3.u32;
  const double in = ctx.f1.f64;
  bool fallback;
  const double out = Curve(ctx, base, cv, in, fallback);
  if (fallback) { ctx.r3.u64 = cv; ctx.f1.f64 = in; return false; }  // nothing done: the recompiled body runs
  if (m == 2) {
    ctx.r3.u64 = cv; ctx.f1.f64 = in;
    __imp__sub_82420720(ctx, base);
    Check(ctx, base, cv, Bits(out), Bits(ctx.f1.f64));
    return true;
  }
  ctx.f1.f64 = out;
  return true;
}

}  // namespace bejeweled3::cv
