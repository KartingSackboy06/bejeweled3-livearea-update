// apply_vita_distort.py: the screen distortion of set-off power gems (the shock waves) without extra passes (2026-12-19).
//
// The game (829DD618, one call for every layer drawn while a wave lives) saves the screen, draws the waves into a half-size map, draws the screen back, copies it,
// and draws all of it again through EFFECT_SCREEN_DISTORT. On the Vita that was ~3 full-screen scenes and copies more in every frame: flame 21 fps, 59 without.
// Here the waves' quads are worked out from the same curves (game thread), a 128x72 map of the shift is filled by the CPU when the picture is copied to the display
// (render thread), and that copy, which is there anyway, reads the picture shifted (present_distort_ps). Differences: things drawn after a wave's layer are
// bent too, and the map is coarser. Waves that carry the gems' heat map as well (manager +576) still go the game's way. Off: nodistortnative.txt.
#include "generated/default/bejeweled3_init.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <vector>

#include <rex/logging.h>

extern std::atomic<uint64_t> g_bejeweled3_game_frames;
REX_EXTERN(__imp__sub_82420BD8);  // a curve's value now (f1)

namespace {
struct Wave { float x, y, w, h, p[4]; };            // the quad in parts of the screen, the strengths of the four rings
struct Frame { uint64_t frame = 0; std::vector<std::vector<Wave>> passes; };
std::mutex g_mutex;
Frame g_now, g_before;

constexpr int kW = 128, kH = 72;
float g_ring[4][256];  // by the squared distance from the middle (0.25 = the quad's edge)

void MakeRings() {
  // IMAGE_HEATWAVE holds four soft rings; raised cosines of the same place and width: middle, half width (parts of the quad).
  constexpr float kRing[4][2] = {{0.0f, 0.46f}, {0.242f, 0.235f}, {0.325f, 0.165f}, {0.368f, 0.128f}};
  for (int i = 0; i < 256; ++i) {
    const float r = std::sqrt((float(i) + 0.5f) / 1024.0f);
    for (int k = 0; k < 4; ++k) {
      const float d = std::fabs(r - kRing[k][0]) / kRing[k][1];
      g_ring[k][i] = d < 1.0f ? 0.5f * (1.0f + std::cos(3.14159265f * d)) : 0.0f;
    }
  }
}
}  // namespace

// The game's thread, in place of 829DD618 + 829D6C38. False: draw it the game's way.
bool Bj3DistortNative(PPCContext& ctx, uint8_t* base, uint32_t manager) {
  static const bool off = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nodistortnative.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
  if (off || REX_LOAD_U8(manager + 576)) return false;
  auto lf = [&](uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; };
  const uint32_t app = REX_LOAD_U32(0x82FB0000u + 9180), list = REX_LOAD_U32(manager + 548);
  if (!app || !list) return false;
  const float height = float(int32_t(REX_LOAD_U32(app + 2160))), left = float(int32_t(REX_LOAD_U32(app + 1620))), top = float(int32_t(REX_LOAD_U32(app + 1624)));
  const float sw = float(int32_t(REX_LOAD_U32(app + 1628))), sh = float(int32_t(REX_LOAD_U32(app + 1632))), alpha = lf(manager + 580);
  if (sw <= 0.0f || sh <= 0.0f) return false;
  const PPCContext saved = ctx;
  auto curve = [&](uint32_t a) { ctx = saved; ctx.r3.u64 = a; __imp__sub_82420BD8(ctx, base); return float(ctx.f1.f64); };
  std::vector<Wave> pass;
  uint32_t n = 0;
  for (uint32_t node = REX_LOAD_U32(list); node != list && n < 64; node = REX_LOAD_U32(node), ++n) {
    const uint32_t p = node + 8;
    const float strength = alpha * curve(p + 264), at = curve(p + 24), size = curve(p + 384), move = curve(p + 144);
    const float x = lf(p + 12) * move + lf(p + 4), y = lf(p + 16) * move + lf(p + 8), s = height / 1200.0f;
    Wave w{((x - size) * s - left) / sw, ((y - size) * s - top) / sh, 2.0f * size * s / sw, 2.0f * size * s / sh, {}};
    constexpr float kAt[4] = {0.0f, 0.333f, 0.667f, 1.0f};
    for (int k = 0; k < 4; ++k) w.p[k] = std::max(0.0f, 1.0f - 3.0f * std::fabs(at - kAt[k])) * strength;
    if (w.w > 0.0f && w.h > 0.0f && w.p[0] + w.p[1] + w.p[2] + w.p[3] > 0.002f) pass.push_back(w);
  }
  ctx = saved;
  const uint64_t frame = g_bejeweled3_game_frames.load(std::memory_order_relaxed);
  static bool told = false;
  if (!told && !pass.empty()) {
    told = true;
    const Wave& w = pass[0];
    REXLOG_INFO("[distort] native: first wave at {:.3f} {:.3f}, {:.3f} x {:.3f}, rings {:.2f} {:.2f} {:.2f} {:.2f}; screen {}x{}, offset {} {}, height {}", w.x, w.y, w.w, w.h,
                w.p[0], w.p[1], w.p[2], w.p[3], sw, sh, left, top, height);
  }
  std::lock_guard lock(g_mutex);
  if (g_now.frame != frame) { std::swap(g_before, g_now); g_now.frame = frame; g_now.passes.clear(); }
  if (!pass.empty() && g_now.passes.size() < 8) g_now.passes.push_back(std::move(pass));
  return true;
}

// The render thread, at the copy to the display: fills the map (two bytes a texel, 128 = no shift; stride in bytes). Returns the scale of the shift, 0 = no wave.
extern "C" float bj3_distort_map(uint8_t* out, int stride) {
  static std::vector<std::vector<Wave>> passes;
  {
    std::lock_guard lock(g_mutex);
    const uint64_t frame = g_bejeweled3_game_frames.load(std::memory_order_relaxed);
    const Frame* f = g_now.frame + 1 == frame || g_now.frame == frame + 1 ? &g_now : g_now.frame == frame ? (g_before.frame + 1 == frame ? &g_before : nullptr) : nullptr;
    if (!f || f->passes.empty()) return 0.0f;
    passes = f->passes;
  }
  static bool made = false;
  if (!made) { MakeRings(); made = true; }
  static float sx[kW * kH], sy[kW * kH], mx[kW * kH], my[kW * kH];
  std::memset(sx, 0, sizeof sx), std::memset(sy, 0, sizeof sy);
  for (size_t k = 0; k < passes.size(); ++k) {
    size_t same = 1;  // the layers of one manager repeat the same waves
    while (k + 1 < passes.size() && passes[k + 1].size() == passes[k].size() && !std::memcmp(passes[k + 1].data(), passes[k].data(), passes[k].size() * sizeof(Wave))) ++k, ++same;
    std::memset(mx, 0, sizeof mx), std::memset(my, 0, sizeof my);
    for (const Wave& w : passes[k]) {
      float ring[256];
      for (int i = 0; i < 256; ++i) ring[i] = std::min(1.0f, w.p[0] * g_ring[0][i] + w.p[1] * g_ring[1][i] + w.p[2] * g_ring[2][i] + w.p[3] * g_ring[3][i]);
      const int x0 = std::clamp(int(std::floor(w.x * kW)), 0, kW), x1 = std::clamp(int(std::ceil((w.x + w.w) * kW)), 0, kW);
      const int y0 = std::clamp(int(std::floor(w.y * kH)), 0, kH), y1 = std::clamp(int(std::ceil((w.y + w.h) * kH)), 0, kH);
      const float du = 1.0f / (w.w * kW);
      for (int y = y0; y < y1; ++y) {
        const float v = ((float(y) + 0.5f) / kH - w.y) / w.h - 0.5f, vv = v * v;
        float u = ((float(x0) + 0.5f) / kW - w.x) / w.w - 0.5f;
        for (int x = x0; x < x1; ++x, u += du) {
          const int i = int((u * u + vv) * 1024.0f);
          if (i >= 256) continue;
          const float a = ring[i], b = 1.0f - a;
          float& px = mx[y * kW + x]; float& py = my[y * kW + x];
          px = px * b + (0.00196f - u) * a;  // the game's 0.50196 - u
          py = py * b + (0.00196f - v) * a;
        }
      }
    }
    for (int i = 0; i < kW * kH; ++i) sx[i] += mx[i] * float(same), sy[i] += my[i] * float(same);
  }
  float most = 0.0f;
  for (int i = 0; i < kW * kH; ++i) most = std::max(most, std::max(std::fabs(sx[i]), std::fabs(sy[i])));
  if (most < 0.004f) return 0.0f;
  const float to = 127.0f / most;
  for (int y = 0; y < kH; ++y)
    for (int x = 0; x < kW; ++x) {
      out[y * stride + 2 * x] = uint8_t(int(128.5f + sx[y * kW + x] * to));
      out[y * stride + 2 * x + 1] = uint8_t(int(128.5f + sy[y * kW + x] * to));
    }
  return most * 255.0f / 127.0f;  // (byte / 255 - 128 / 255) * this = the shift in quad parts
}
