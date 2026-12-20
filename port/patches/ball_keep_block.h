// bejeweled3-vita (apply_vita_ball_keep.py, 2026-12-19): the menus' crystal balls (829FEE20) are drawn in full 12 times a
// second, at most two balls in one frame; in between their images are put into the target's batch again as finished
// vertices, at the ball's position and size of this frame. Moving a row of balls stays smooth: only what happens inside
// a ball (glass, glow, sparkles, icon) has the lower rate.
// Kept only while the ball is at rest: not opening into a game, the same highlight, colours and target. Anything else, or
// a ball the clip rectangle would cut off, is drawn by the game's code as before.
// Off: ux0:data/bejeweled3/noballkeep.txt. Check: ballkeepcheck.txt (vertices that were not recorded are counted).
#pragma once
#include <chrono>
#include "bj3_text_cache.h"

REX_EXTERN(sub_82420BD8);
extern uint64_t g_bj3_flush_verts;  // bejeweled3_frame_hooks.cpp: vertices handed to the device so far
void Bj3BallKeepStats(const char* line);

namespace bejeweled3::ballkeep {
using ::bejeweled3::blit::LF;
constexpr double kEvery = 1000.0 / 12.0;  // ms between two full draws of a ball
constexpr uint32_t kPerFrame = 2;
enum Why { kOpening, kMesh, kMatrix, kOther, kWhyCount };
struct Ball {
  uint32_t widget = 0, frame = 0, tries = 0, skip_until = 0;
  bool ready = false;
  double at = 0;
  uint32_t key[64];
  uint32_t nkey = 0;
  float size = 0, cx = 0, cy = 0, box[4] = {};
  std::vector<float> local, off;  // the corners on the target; per image: what is subtracted from them
  ::bejeweled3::textcache::Entry e;
};
inline std::vector<std::unique_ptr<Ball>> g_balls;
inline Ball* g_now = nullptr;       // being recorded
inline Ball* g_ending = nullptr;    // recorded, its Graphics changes still to be noted
inline uint32_t g_before[32];
inline uint32_t g_frame = 1, g_done = 0;
inline double g_time = 0;
inline float g_zoom_seen = 0;
inline uint64_t g_n[8] = {}, g_why[kWhyCount] = {}, g_images = 0, g_lost = 0, g_mark = 0;
inline uint32_t g_diff[64] = {};  // which word of the state changed when a recorded ball was drawn again (diagnosis)
inline bool On() { static const bool on = !::bejeweled3::textcache::File("ux0:data/bejeweled3/noballkeep.txt"); return on; }
inline bool Checking() { static const bool on = ::bejeweled3::textcache::File("ux0:data/bejeweled3/ballkeepcheck.txt"); return on; }
inline float Curve(PPCContext& ctx, uint8_t* base, uint32_t a) { ctx.r3.u64 = a; sub_82420BD8(ctx, base); return float(ctx.f1.f64); }

inline void Report() {
  char s[320];
  std::snprintf(s, sizeof s,
                "[ballkeep] %llu balls: %llu replayed, %llu recorded, %llu not recordable, %llu changing, %llu outside the clip; "
                "not at rest: opening %llu, mesh %llu, matrix %llu, other %llu; %.1f images each; %llu vertices missed",
                (unsigned long long)g_n[0], (unsigned long long)g_n[1], (unsigned long long)g_n[2], (unsigned long long)g_n[3],
                (unsigned long long)g_n[4], (unsigned long long)g_n[5], (unsigned long long)g_why[0], (unsigned long long)g_why[1],
                (unsigned long long)g_why[2], (unsigned long long)g_why[3], g_n[2] ? double(g_images) / double(g_n[2]) : 0.0,
                (unsigned long long)g_lost);
  ::Bj3BallKeepStats(s);
  char t[200];
  int k = std::snprintf(t, sizeof t, "[ballkeep] state words that changed:");
  for (int m = 0; m < 5; ++m) {
    int best = -1;
    for (int i = 0; i < 64; ++i) if (g_diff[i] && (best < 0 || g_diff[i] > g_diff[best])) best = i;
    if (best < 0) break;
    k += std::snprintf(t + k, sizeof t - k, " %d x%u", best, g_diff[best]);
    g_diff[best] = 0;
  }
  std::memset(g_diff, 0, sizeof g_diff);
  ::Bj3BallKeepStats(t);
}

// The recorded corners at the ball's present place.
inline void Place(Ball& b, float s, float cx, float cy) {
  uint8_t* v = b.e.verts.data();
  const float* q = b.local.data();
  const float tx = cx - s * b.cx, ty = cy - s * b.cy;
  for (size_t i = 0; i < b.off.size() / 2; ++i) {
    const float ox = tx - b.off[2 * i], oy = ty - b.off[2 * i + 1];
    for (int k = 0; k < 4; ++k, v += 32, q += 2) {
      ::bejeweled3::textcache::PutF(v, s * q[0] + ox);
      ::bejeweled3::textcache::PutF(v + 4, s * q[1] + oy);
    }
  }
}

// 0: draw as ever, 1: drawn from the record, 2: draw, it is being recorded (End must follow).
inline int Begin(PPCContext& ctx, uint8_t* base, uint32_t w, uint32_t g) {
  namespace tc = ::bejeweled3::textcache;
  namespace bl = ::bejeweled3::blit;
  if (!On() || !bl::NativeOn() || bl::g_capture) return 0;
  if ((++g_n[0] & 4095) == 0) Report();
  const uint32_t app = REX_LOAD_U32(0x82FB23DCu), d = REX_LOAD_U32(g + 112);
  if (!app || !d || REX_LOAD_U32(d) != 0x820711DCu) { ++g_why[kOther]; return 0; }
  const bool plain = REX_LOAD_U8(w + 1412) != 0;  // without glass mesh and effects
  if (REX_LOAD_U8(app + 1479) && REX_LOAD_U8(w + 1416)) { ++g_why[kOther]; return 0; }
  const uint32_t ref = REX_LOAD_U32(w + 328);
  if (!plain && (REX_LOAD_U32(w + 332) || (ref && REX_LOAD_U32(ref)))) { ++g_why[kMesh]; return 0; }
  if (REX_LOAD_U32(d + 68) != REX_LOAD_U32(d + 72)) { ++g_why[kMatrix]; return 0; }

  Ball* b = nullptr;
  for (auto& p : g_balls) if (p->widget == w) { b = p.get(); break; }
  if (!b) {
    if (g_balls.size() >= 48) g_balls.clear();  // pages that are gone
    g_balls.push_back(std::make_unique<Ball>());
    b = g_balls.back().get();
    b->widget = w;
    g_time = 0;
  }
  if (b->frame == g_frame || g_time == 0) {  // the first ball of a new frame
    ++g_frame;
    g_done = 0;
    g_time = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now().time_since_epoch()).count();
  }
  b->frame = g_frame;

  float size = Curve(ctx, base, w + 488);
  const float unit = LF(base, w + 736), zoom = Curve(ctx, base, w + 368);
  if (unit > 0.0f) size /= unit;
  if (!(size > 1e-4f)) { ++g_why[kOther]; return 0; }
  if (zoom > 0.0f && zoom != g_zoom_seen) { g_zoom_seen = zoom; ++g_why[kOpening]; return 0; }  // opening into a game
  float cx = LF(base, g + 8) + 0.5f * float(int32_t(REX_LOAD_U32(w + 52))),
        cy = LF(base, g + 12) + 0.5f * float(int32_t(REX_LOAD_U32(w + 56)));
  if (!plain && REX_LOAD_U8(w + 1413)) {  // the offset the game adds (829FEF28)
    const float f = (1.0f - zoom) * float(int32_t(REX_LOAD_U32(app + 2160))) / 1200.0f;
    cx += f * Curve(ctx, base, w + 744);
    cy += f * Curve(ctx, base, w + 864);
  }

  uint32_t key[64], n = 0;
  auto put = [&](uint32_t v) { key[n++] = v; };
  tc::CopyGuest(base, reinterpret_cast<uint8_t*>(g_before), g, 128);
  for (uint32_t i = 0; i < 32; ++i)
    if (i != 2 && i != 3 && (i < 8 || i > 14) && i != 29) put(g_before[i]);
  const uint32_t c0 = REX_LOAD_U32(g + 48), c1 = REX_LOAD_U32(g + 52);
  put(c1 != c0);
  for (uint32_t i = 0; i < 4; ++i) put(c1 != c0 ? REX_LOAD_U32(c1 - 16 + 4 * i) : 0);
  for (uint32_t o : {4u, 40u, 56u, 60u, 116u}) put(REX_LOAD_U32(d + o));
  for (uint32_t o : {52u, 56u, 160u, 180u, 356u, 360u, 1364u}) put(REX_LOAD_U32(w + o));
  put(REX_LOAD_U8(w + 84)); put(REX_LOAD_U8(w + 1412)); put(REX_LOAD_U8(w + 1413)); put(REX_LOAD_U8(w + 1415)); put(REX_LOAD_U8(w + 1416)); put(REX_LOAD_U8(0x82B1A578u));
  uint32_t z; std::memcpy(&z, &zoom, 4); put(z);

  const bool same = b->ready && b->nkey == n && std::memcmp(b->key, key, 4 * n) == 0;
  if (b->ready && !same && b->nkey == n)
    for (uint32_t i = 0; i < n; ++i) g_diff[i] += b->key[i] != key[i];
  const double age = g_time - b->at;
  if (same && (age < kEvery || (g_done >= kPerFrame && age < 3 * kEvery))) {
    const float s = size / b->size;
    const int32_t x = int32_t(REX_LOAD_U32(g + 32)), y = int32_t(REX_LOAD_U32(g + 36)), cw = int32_t(REX_LOAD_U32(g + 40)),
                  ch = int32_t(REX_LOAD_U32(g + 44));
    const bool whole = x <= 0 && y <= 0 && x + cw >= int32_t(REX_LOAD_U32(d + 56)) && y + ch >= int32_t(REX_LOAD_U32(d + 60));
    const float l = s * (b->box[0] - b->cx) + cx, t = s * (b->box[1] - b->cy) + cy, r = s * (b->box[2] - b->cx) + cx,
                o = s * (b->box[3] - b->cy) + cy;
    if (whole || (l >= float(x) && t >= float(y) && r < float(x + cw) && o < float(y + ch))) {
      Place(*b, s, cx, cy);
      if (tc::VertexReplay(ctx, base, b->e, g)) {
        ++g_n[1];
        b->tries = 0;
        for (const auto& c : b->e.g_end) std::memcpy(REX_RAW_ADDR(g + c.first), &c.second, 4);
        return 1;
      }
    } else {
      ++g_n[5];
    }
  }
  if (g_frame < b->skip_until) { ++g_n[4]; return 0; }
  if (++b->tries > 3) { b->tries = 0; b->skip_until = g_frame + 8; b->ready = false; ++g_n[4]; return 0; }  // never used: a ball that changes all the time
  ++g_done;
  b->ready = false;
  std::memcpy(b->key, key, 4 * n);
  b->nkey = n;
  b->size = size; b->cx = cx; b->cy = cy;
  b->at = g_time;
  if (Checking()) g_mark = g_bj3_flush_verts + REX_LOAD_U32(d + 88);
  bl::g_ops.clear(); bl::g_capture_bad = false; bl::g_capture = true;
  tc::g_in_orig = true;
  g_now = b;
  return 2;
}

// The ball itself is drawn: its images become the record.
inline void End(uint8_t* base, uint32_t g) {
  namespace bl = ::bejeweled3::blit;
  Ball* b = g_now;
  if (!b) return;
  g_now = nullptr;
  bl::g_capture = false;
  ::bejeweled3::textcache::g_in_orig = false;
  const auto& ops = bl::g_ops;
  const uint32_t d = REX_LOAD_U32(g + 112);
  if (Checking()) {
    const uint64_t n = g_bj3_flush_verts + REX_LOAD_U32(d + 88) - g_mark;
    g_lost += n > 6 * ops.size() ? n - 6 * ops.size() : 6 * ops.size() - n;
  }
  bool ok = !bl::g_capture_bad && !ops.empty() && ops.size() < 4000;
  for (const auto& op : ops) ok = ok && op.self == d;
  if (!ok) { ++g_n[3]; b->skip_until = g_frame + 30; return; }
  auto& e = b->e;
  e.runs.clear(); e.verts.clear(); e.raw_uv.clear(); e.g_end.clear();
  b->local.clear(); b->off.clear();
  e.self = d;
  b->box[0] = b->box[1] = 1e9f; b->box[2] = b->box[3] = -1e9f;
  for (const auto& op : ops) {
    if (e.runs.empty() || e.runs.back().img != op.img || e.runs.back().data != op.data || e.runs.back().src != op.src ||
        e.runs.back().mode != op.mode || e.runs.back().v264 != op.v264 || e.runs.back().tex != op.tex) {
      ::bejeweled3::textcache::Run r{};
      r.img = op.img; r.data = op.data; r.src = op.src; r.mode = op.mode; r.v264 = op.v264; r.tex = op.tex;
      r.first = uint32_t(e.verts.size() / 128);
      r.uv_state = -1;
      e.runs.push_back(r);
    }
    ++e.runs.back().count;
    e.verts.insert(e.verts.end(), op.verts, op.verts + 128);
    b->off.push_back(op.sx); b->off.push_back(op.sy);
    for (int k = 0; k < 4; ++k) {
      uint32_t uv[2];
      std::memcpy(uv, op.verts + 32 * k + 24, 8);
      e.raw_uv.push_back(uv[0]); e.raw_uv.push_back(uv[1]);
      const float X = ::bejeweled3::textcache::GetF(op.verts + 32 * k) + op.sx, Y = ::bejeweled3::textcache::GetF(op.verts + 32 * k + 4) + op.sy;
      b->local.push_back(X); b->local.push_back(Y);
      b->box[0] = std::min(b->box[0], X); b->box[1] = std::min(b->box[1], Y);
      b->box[2] = std::max(b->box[2], X); b->box[3] = std::max(b->box[3], Y);
    }
  }
  ++g_n[2];
  g_images += ops.size();
  g_ending = b;
}

// The game's function is at its end: what it leaves changed in the Graphics.
inline void Done(uint8_t* base, uint32_t g) {
  Ball* b = g_ending;
  if (!b) return;
  g_ending = nullptr;
  ::bejeweled3::textcache::Changes(base, g, g_before, b->e.g_end);
  for (const auto& c : b->e.g_end)
    if (c.first == 8 || c.first == 12 || (c.first >= 32 && c.first < 60) || c.first == 116) { ++g_n[3]; b->skip_until = g_frame + 30; return; }
  b->ready = true;
}
}  // namespace bejeweled3::ballkeep

__attribute__((weak)) int Bejeweled3BallBegin(PPCContext& ctx, uint8_t* base, uint32_t w, uint32_t g) { return ::bejeweled3::ballkeep::Begin(ctx, base, w, g); }
__attribute__((weak)) void Bejeweled3BallEnd(uint8_t* base, uint32_t g) { ::bejeweled3::ballkeep::End(base, g); }
__attribute__((weak)) void Bejeweled3BallDone(uint8_t* base, uint32_t g) { ::bejeweled3::ballkeep::Done(base, g); }
