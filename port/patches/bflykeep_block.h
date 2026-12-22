// bejeweled3-vita (apply_vita_bfly_keep.py, 2026-12-22): the butterflies of Butterflies (pieces with flag 0x80). The game's piece
// draw 82A32330 draws each one as a cel, two wings through a transform and a second cel: four draws, each with all its device
// state calls, every frame (Vita, 15 butterflies: ~10 % of core 0).
// A butterfly's picture depends on its colour cel, the wing beat (curve at piece+1528), the screen scale, the colour and draw
// state; where it is, on the piece's place. The first butterfly with a picture is drawn by the game while its four images are
// recorded as finished vertices (the text cache's capture); every other butterfly with that picture (the wing beat in 48 steps)
// is moved there and all of them are put into the batch together after the piece loop, the device state set once per image.
// Visual only: no game state is read back. Butterflies are drawn after the gems, all bodies after all wings.
// Off: ux0:data/bejeweled3/nobflykeep.txt. Check: bflykeepcheck.txt (every 7th butterfly from the record is drawn by the game
// again and compared: bodies exactly, wings within the 48-step beat).
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>
#include <vector>
#include "bj3_text_cache.h"

REX_EXTERN(sub_82420BD8);
void Bj3BflyKeepStats(const char* line);  // bejeweled3_frame_hooks.cpp: log

namespace bejeweled3::bflykeep {
namespace tc = ::bejeweled3::textcache;
namespace bl = ::bejeweled3::blit;
using bl::LF;
constexpr float kSteps = 48.0f;  // wing beat steps per unit of the curve (24: wings up to 1.9 px off)
constexpr uint32_t kKeyN = 27;
inline bool On() { static const bool on = !tc::File("ux0:data/bejeweled3/nobflykeep.txt"); return on; }
inline bool Checking() { static const bool on = tc::File("ux0:data/bejeweled3/bflykeepcheck.txt"); return on; }

struct Rec {
  uint32_t key[kKeyN];
  bool bad = false;           // the game's drawing could not be recorded: always drawn by the game
  bl::Op op[4];               // back cel, wing, wing, front cel
  int32_t ox = 0, oy = 0;     // where it was recorded (whole pixels on the target)
  float box[4] = {};          // its corners' extent
};
struct Item { const Rec* r; int32_t dx, dy; };
inline std::unordered_map<uint64_t, Rec> g_recs;
inline std::vector<Item> g_items;
inline tc::Entry g_e;
inline bool g_loop = false, g_recording = false;
inline uint32_t g_g = 0;
inline uint32_t g_key[kKeyN];
inline uint64_t g_hash = 0;
inline int32_t g_ox = 0, g_oy = 0, g_cdx = 0, g_cdy = 0;
inline const Rec* g_check = nullptr;
// butterflies, from the record, recorded, not recordable, cut by the clip, other, replays failed, checked, bodies off, wings/state off
inline uint64_t g_n[10] = {}, g_flushes = 0, g_checks = 0;
inline double g_wing_off = 0;

inline void Report() {
  char s[360];
  std::snprintf(s, sizeof s,
                "[bflykeep] %llu butterflies: %llu from the record, %llu recorded, %llu not recordable, %llu cut by the clip, %llu other; "
                "%zu records, %llu replays failed; check: %llu, bodies off %llu, wings/state off %llu, wings up to %.2f px",
                (unsigned long long)g_n[0], (unsigned long long)g_n[1], (unsigned long long)g_n[2], (unsigned long long)g_n[3],
                (unsigned long long)g_n[4], (unsigned long long)g_n[5], g_recs.size(), (unsigned long long)g_n[6],
                (unsigned long long)g_n[7], (unsigned long long)g_n[8], (unsigned long long)g_n[9], g_wing_off);
  ::Bj3BflyKeepStats(s);
}

inline bool Inside(uint8_t* base, uint32_t g, const float* box, int32_t dx, int32_t dy) {
  int32_t c[4];
  for (int i = 0; i < 4; ++i) c[i] = int32_t(REX_LOAD_U32(g + 32 + 4 * i));
  return box[0] + float(dx) >= float(c[0] + 1) && box[1] + float(dy) >= float(c[1] + 1) &&
         box[2] + float(dx) <= float(c[0] + c[2] - 1) && box[3] + float(dy) <= float(c[1] + c[3] - 1);
}

inline void Capture() {
  bl::g_ops.clear();
  bl::g_capture_bad = false;
  bl::g_capture = true;
  tc::g_in_orig = true;
  g_recording = true;
}

// At the butterfly branch of 82A32330: g r29, piece r30, the piece's place r23 (y) and r24 (x), r26, the app r27, f23 f25 f27 f28.
// 1: put into the batch after the piece loop (skip the branch); 2: the branch draws and End follows; 0: the branch draws.
inline int Piece(PPCContext& ctx, uint8_t* base, uint32_t g, uint32_t piece, int32_t r23, int32_t r24, uint32_t r26, uint32_t r27,
                 double f23, double f25, double f27, double f28) {
  if (!On() || !g_loop || !bl::NativeOn() || bl::g_capture || tc::g_in_orig) return 0;
  ++g_n[0];
  const uint32_t d = REX_LOAD_U32(g + 112);
  if (!d || REX_LOAD_U32(d + 68) != REX_LOAD_U32(d + 72) || REX_LOAD_U32(REX_LOAD_U32(d) + 332) != 0x8255F178u ||
      REX_LOAD_U32(d + 40) != 32 || (g_g && g != g_g)) {
    ++g_n[5];
    return 0;
  }
  const int32_t s = int32_t(REX_LOAD_U32(REX_LOAD_U32(r27 + 9180) + 2160));
  auto at = [&](int32_t v) { return int32_t(uint32_t(s) * uint32_t(v)) / 1200; };  // mullw, divw by r28 (1200)
  const int32_t px = at(r24), py = at(r23);
  ctx.r3.u64 = piece + 1528;
  ctx.lr = 0x82A32800u;
  sub_82420BD8(ctx, base);
  const float beat = float(ctx.f1.f64);
  uint32_t k[kKeyN];
  uint32_t n = 0;
  auto put = [&](uint32_t v) { k[n++] = v; };
  auto bits = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; };
  put(REX_LOAD_U32(piece + 576));
  put(uint32_t(s));
  put(bits(float(f23))); put(bits(float(f25))); put(bits(float(f27))); put(bits(float(f28)));
  put(REX_LOAD_U32(r26 + 220));
  put(uint32_t(int32_t(std::lround(double(beat) * kSteps))));
  put(uint32_t(at(r24 + 56) - px)); put(uint32_t(at(r23 + 64) - py)); put(uint32_t(at(r24 + 72) - px));
  const uint32_t stk0 = REX_LOAD_U32(g + 48), stk1 = REX_LOAD_U32(g + 52);  // 8240BB08: the colour to draw with
  const bool pushed = (int32_t(stk1 - stk0) >> 4) != 0, colorize = REX_LOAD_U8(g + 104) != 0;
  const uint32_t colp = pushed ? (colorize ? g + 64 : stk1 - 16) : (colorize ? g + 80 : 0x82AD3C1Cu);
  for (uint32_t i = 0; i < 4; ++i) put(REX_LOAD_U32(colp + 4 * i));
  put(REX_LOAD_U32(g + 100)); put(REX_LOAD_U8(g + 104)); put(REX_LOAD_U32(g + 16)); put(REX_LOAD_U32(g + 20));
  const float gx = LF(base, g + 8), gy = LF(base, g + 12);
  const int32_t ix = int32_t(gx), iy = int32_t(gy);
  put(bits(gx - float(ix))); put(bits(gy - float(iy)));
  put(d); put(REX_LOAD_U32(0x82FAD7E4u)); put(REX_LOAD_U32(0x82FADCA4u)); put(REX_LOAD_U32(0x82FAD5B8u));
  const int32_t ox = ix + px, oy = iy + py;
  uint64_t h = 1469598103934665603ull;
  for (uint32_t i = 0; i < n; ++i) { h ^= k[i]; h *= 1099511628211ull; }
  auto it = g_recs.find(h);
  if (it != g_recs.end()) {
    const Rec& r = it->second;
    if (std::memcmp(r.key, k, sizeof k) != 0 || r.bad) { ++g_n[r.bad ? 3 : 5]; return 0; }
    const int32_t dx = ox - r.ox, dy = oy - r.oy;
    if (!Inside(base, g, r.box, dx, dy)) { ++g_n[4]; return 0; }
    if (Checking() && ++g_checks % 7 == 0) {
      g_check = &r; g_cdx = dx; g_cdy = dy;
      Capture();
      return 2;
    }
    g_items.push_back({&r, dx, dy});
    g_g = g;
    ++g_n[1];
    return 1;
  }
  if (g_recs.size() >= 4096) {
    if (!g_items.empty()) { ++g_n[5]; return 0; }
    g_recs.clear();
  }
  std::memcpy(g_key, k, sizeof k);
  g_hash = h; g_ox = ox; g_oy = oy; g_check = nullptr;
  Capture();
  return 2;
}

// The end of the branch: the four images it drew.
inline void End(uint8_t* base, uint32_t g) {
  if (!g_recording) return;
  g_recording = false;
  bl::g_capture = false;
  tc::g_in_orig = false;
  const auto& ops = bl::g_ops;
  const uint32_t d = REX_LOAD_U32(g + 112);
  bool ok = !bl::g_capture_bad && ops.size() == 4;
  for (const auto& op : ops) ok = ok && op.self == d;  // a clip rectangle given is fine: a cut image is capture_bad, and Inside() keeps it whole
  if (const Rec* r = g_check) {
    g_check = nullptr;
    ++g_n[7];
    bool body = ok, other = ok;
    for (int q = 0; ok && q < 4; ++q) {
      const bl::Op &a = ops[q], &b = r->op[q];
      other = other && a.img == b.img && a.data == b.data && a.src == b.src && a.mode == b.mode && a.v264 == b.v264 && a.tex == b.tex;
      for (int c = 0; c < 4; ++c) {
        const uint8_t *x = a.verts + 32 * c, *y = b.verts + 32 * c;
        const double off = std::max(std::fabs(double(tc::GetF(x)) - (double(tc::GetF(y)) + g_cdx)),
                                    std::fabs(double(tc::GetF(x + 4)) - (double(tc::GetF(y + 4)) + g_cdy)));
        const bool same = std::memcmp(x + 8, y + 8, 24) == 0;  // depth, w, colour, texture coordinates
        if (q == 0 || q == 3) body = body && off < 0.01 && same;
        else { other = other && same; g_wing_off = std::max(g_wing_off, off); }
      }
    }
    g_n[8] += !body;
    g_n[9] += !other;
    return;
  }
  Rec r;
  std::memcpy(r.key, g_key, sizeof r.key);
  if (!ok) {
    r.bad = true;
    g_recs[g_hash] = r;
    ++g_n[3];
    return;
  }
  r.box[0] = r.box[1] = 1e9f; r.box[2] = r.box[3] = -1e9f;
  for (int q = 0; q < 4; ++q) {
    r.op[q] = ops[q];
    for (int c = 0; c < 4; ++c) {
      const float X = tc::GetF(ops[q].verts + 32 * c), Y = tc::GetF(ops[q].verts + 32 * c + 4);
      r.box[0] = std::min(r.box[0], X); r.box[1] = std::min(r.box[1], Y);
      r.box[2] = std::max(r.box[2], X); r.box[3] = std::max(r.box[3], Y);
    }
  }
  r.ox = g_ox; r.oy = g_oy;
  if (!Inside(base, g, r.box, 0, 0)) { ++g_n[4]; return; }  // the clip may have cut it: not a record
  g_recs[g_hash] = r;
  ++g_n[2];
}

// The board's piece loop (82A26FE8) starts.
inline void Begin() {
  g_loop = true;
  g_items.clear();
  g_g = 0;
}

// The piece loop is over: every butterfly from the record, image by image.
inline void Flush(PPCContext& ctx, uint8_t* base, uint32_t sp) {
  g_loop = false;
  if (!g_items.empty()) {
    const uint32_t g = g_g;
    tc::Entry& e = g_e;
    e.runs.clear(); e.verts.clear(); e.raw_uv.clear();
    e.self = REX_LOAD_U32(g + 112);
    for (int q = 0; q < 4; ++q)
      for (const Item& it : g_items) {
        const bl::Op& op = it.r->op[q];
        if (e.runs.empty() || e.runs.back().img != op.img || e.runs.back().data != op.data || e.runs.back().src != op.src ||
            e.runs.back().mode != op.mode || e.runs.back().v264 != op.v264 || e.runs.back().tex != op.tex) {
          tc::Run r{};
          r.img = op.img; r.data = op.data; r.src = op.src; r.mode = op.mode; r.v264 = op.v264; r.tex = op.tex;
          r.first = uint32_t(e.verts.size() / 128);
          r.uv_state = -1;
          e.runs.push_back(r);
        }
        ++e.runs.back().count;
        const size_t at = e.verts.size();
        e.verts.insert(e.verts.end(), op.verts, op.verts + 128);
        for (int c = 0; c < 4; ++c) {
          uint8_t* v = e.verts.data() + at + 32 * c;
          tc::PutF(v, tc::GetF(v) + float(it.dx));
          tc::PutF(v + 4, tc::GetF(v + 4) + float(it.dy));
          uint32_t uv[2];
          std::memcpy(uv, v + 24, 8);
          e.raw_uv.push_back(uv[0]);
          e.raw_uv.push_back(uv[1]);
        }
      }
    ctx.r1.u32 = sp;
    if (!tc::VertexReplay(ctx, base, e, g)) {
      ++g_n[6];
      g_items.clear();
      g_recs.clear();  // the images' state changed: record again
    }
    g_items.clear();
  }
  if (++g_flushes % 1800 == 0 && g_n[0]) Report();
}
}  // namespace bejeweled3::bflykeep
