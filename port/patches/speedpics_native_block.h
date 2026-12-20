// apply_vita_speed_pictures.py: the speed bonus text of Lightning without painting it again each time (see there).
#pragma once
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#if defined(__ARM_NEON)
#include <arm_neon.h>
#endif
void Bj3SpeedPicsLog(const char* what, int a, int b, int c, int d);
namespace bejeweled3::speedpics {
inline bool Switch(const char* path) { std::FILE* f = std::fopen(path, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline const bool kOff = Switch("ux0:data/bejeweled3/nospeedpics.txt"), kCheck = Switch("ux0:data/bejeweled3/speedpicscheck.txt");
constexpr int kFrames = 12, kWarm = 18;  // at 12 pictures a second: one second of flames, after they have burnt for 1.5 s
inline std::vector<uint8_t> g_flames, g_text, g_want;
inline int g_fw, g_fh, g_have, g_warm, g_show;
inline bool g_complete;  // the loop is full: the flame effect needs no updates and no drawing any more
inline bool Complete() { return g_complete; }
struct TextKey { uint32_t picture, width, height, bonus, count, colour[4], scale; };
inline TextKey g_key{}, g_now{};
inline bool g_text_hit;

inline uint32_t Call(PPCContext& ctx, uint8_t* base, uint32_t object, uint32_t slot) {
  ctx.r3.u64 = object;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(object) + slot));
  return ctx.r3.u32;
}
// before the flame picture is painted; true: it is filled already, or nothing looks at it
inline bool Flames(PPCContext& ctx, uint8_t* base, uint32_t board) {
  if (kOff) return false;
  const uint32_t pic = REX_LOAD_U32(board + 4168);
  if (int32_t(REX_LOAD_U32(board + 4136)) <= 0) { if (!g_complete) g_warm = 0; return true; }  // a double: no flames, only the plain text
  const int w = int(REX_LOAD_U32(pic + 44)), h = int(REX_LOAD_U32(pic + 48));
  if (w != g_fw || h != g_fh) g_fw = w, g_fh = h, g_have = g_warm = 0, g_complete = false, g_flames.clear();
  if (!g_complete) return false;
  g_show = (g_show + 1) % kFrames;  // Mix reads them straight from the loop
  return true;
}
inline void FlamesDone(PPCContext& ctx, uint8_t* base, uint32_t board) {
  if (kOff || g_complete || ++g_warm <= kWarm || g_fw <= 0 || g_fh <= 0 || g_fw * g_fh > 1 << 18) return;
  const uint32_t bits = Call(ctx, base, REX_LOAD_U32(board + 4168), 68);
  if (!bits) return;
  const size_t n = size_t(g_fw) * g_fh * 4;
  g_flames.resize(n * kFrames);
  std::memcpy(g_flames.data() + n * g_have, REX_RAW_ADDR(bits), n);
  if (++g_have == kFrames) g_complete = true, g_show = 0, Bj3SpeedPicsLog("flames kept", g_fw, g_fh, kFrames, int(n * kFrames / 1024));
  if (kCheck && g_complete) if (std::FILE* f = std::fopen("ux0:data/bejeweled3/speedflames.raw", "wb")) std::fwrite(g_flames.data(), 1, g_flames.size(), f), std::fclose(f);
}
// before the text is painted (its picture is cleared); true: the same text as last time, put back
inline bool Text(PPCContext& ctx, uint8_t* base, uint32_t board) {
  g_text_hit = false;
  if (kOff) return false;
  const uint32_t pic = REX_LOAD_U32(board + 4164);
  Call(ctx, base, board, 504);  // the score's multiplier (f1)
  const float scale = float(ctx.f1.f64);
  g_now = {pic, REX_LOAD_U32(pic + 44), REX_LOAD_U32(pic + 48), REX_LOAD_U32(board + 4144), REX_LOAD_U32(board + 4152),
           {REX_LOAD_U32(board + 4184), REX_LOAD_U32(board + 4188), REX_LOAD_U32(board + 4192), REX_LOAD_U32(board + 4196)}, 0};
  std::memcpy(&g_now.scale, &scale, 4);
  const size_t n = size_t(g_now.width) * g_now.height * 4;
  g_text_hit = n && g_text.size() == n && !std::memcmp(&g_now, &g_key, sizeof g_key);
  if (!g_text_hit || kCheck) return false;
  const uint32_t bits = Call(ctx, base, pic, 68);
  if (!bits) { g_text_hit = false; return false; }
  std::memcpy(REX_RAW_ADDR(bits), g_text.data(), n);
  return true;
}
inline void TextDone(PPCContext& ctx, uint8_t* base, uint32_t board) {
  if (kOff || (g_text_hit && !kCheck)) return;
  const size_t n = size_t(g_now.width) * g_now.height * 4;
  if (!n || n > 1 << 20) return;
  const uint32_t bits = Call(ctx, base, REX_LOAD_U32(board + 4164), 68);
  if (!bits) return;
  if (kCheck && g_text_hit) {
    static int same, bad;
    if (std::memcmp(g_text.data(), REX_RAW_ADDR(bits), n)) ++bad; else ++same;
    if ((same + bad) % 20 == 0) Bj3SpeedPicsLog("text: same, different", same, bad, int(g_now.width), int(g_now.height));
  }
  g_text.resize(n);
  std::memcpy(g_text.data(), REX_RAW_ADDR(bits), n);
  g_key = g_now;
}
// the flames shine through the text left of `limit`: each colour times the text's brightness (its blue), the text's alpha stays
inline void Row(uint8_t* text, const uint8_t* flame, int n) {
  int x = 0;
#if defined(__ARM_NEON)
  for (; x + 16 <= n; x += 16) {
    uint8x16x4_t t = vld4q_u8(text + x * 4);
    const uint8x16x4_t f = vld4q_u8(flame + x * 4);
    const uint8x8_t lo = vget_low_u8(t.val[3]), hi = vget_high_u8(t.val[3]);
    for (int c = 1; c < 4; ++c)
      t.val[c] = vcombine_u8(vshrn_n_u16(vmull_u8(vget_low_u8(f.val[c]), lo), 8), vshrn_n_u16(vmull_u8(vget_high_u8(f.val[c]), hi), 8));
    vst4q_u8(text + x * 4, t);
  }
#endif
  for (; x < n; ++x) {
    uint8_t* t = text + x * 4;
    const uint8_t* f = flame + x * 4;
    const uint32_t k = t[3];
    t[1] = uint8_t(f[1] * k >> 8), t[2] = uint8_t(f[2] * k >> 8), t[3] = uint8_t(f[3] * k >> 8);
  }
}
inline bool Mix(uint8_t* base, uint32_t board, uint32_t text, uint32_t flames, int32_t limit) {
  if (kOff) return false;
  const uint32_t pic = REX_LOAD_U32(board + 4164);
  const int w = int(REX_LOAD_U32(pic + 44)), h = int(REX_LOAD_U32(pic + 48)), n = limit < w ? limit : w;
  if (w <= 0 || h <= 0) return true;
  if (g_complete && (w != g_fw || h != g_fh)) return true;  // never: the two pictures are made the same size
  const uint8_t* f = g_complete ? g_flames.data() + size_t(g_show) * w * h * 4 : REX_RAW_ADDR(flames);
  uint8_t* t = REX_RAW_ADDR(text);
  if (kCheck) { g_want.assign(t, t + size_t(w) * h * 4); t = g_want.data(), f = REX_RAW_ADDR(flames); }
  if (n > 0) for (int y = 0; y < h; ++y) Row(t + size_t(y) * w * 4, f + size_t(y) * w * 4, n);
  return !kCheck;
}
inline void MixDone(uint8_t* base, uint32_t text) {  // check mode: the game has mixed them itself
  static int same, bad;
  if (same + bad == 60) if (std::FILE* f = std::fopen("ux0:data/bejeweled3/speedtext.raw", "wb")) std::fwrite(g_want.data(), 1, g_want.size(), f), std::fclose(f);
  if (std::memcmp(g_want.data(), REX_RAW_ADDR(text), g_want.size())) ++bad; else ++same;
  if ((same + bad) % 20 == 0) Bj3SpeedPicsLog("mix: same, different", same, bad, 0, 0);
}
}  // namespace bejeweled3::speedpics
