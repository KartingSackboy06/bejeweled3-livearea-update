// bejeweled3-vita (apply_vita_sparks_native.py, 2026-12-19): the sparks of a star or supernova gem's lightning.
// The lightning update sub_82A21BA0 makes 20 effects of kind 13 (464-byte objects, sub_829D9B00) for every cell a bolt passes:
// ~300 for a star gem, ~900 for a supernova. Their life is fixed at birth (a random place and speed, 2 % drag per update, 14 pictures,
// 3 to 6 updates each), so here they are small records in one list: Burst makes them with the same random numbers in the same order,
// Step is their part of the effects manager's update (sub_829DC9A0, list 13), Draw their part of its drawing (sub_829DF7D8): the
// first one by the game's own call, which sets the device state, the others straight into the image's vertex batch.
// Off: ux0:data/bejeweled3/nosparks.txt. Check: sparkcheck.txt: the game makes and draws its own as well, every one is compared.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>
#include "bj3_blit_native.h"

REX_EXTERN(__imp__sub_824210B0);  // the game's random number, 31 bits
REX_EXTERN(sub_829CB120);         // draw one picture of an image into a rectangle
REX_EXTERN(sub_8240BB58);         // Graphics::SetColor
void Bj3SparksReport(uint64_t made, uint64_t checked, uint64_t bad, uint32_t live, uint64_t direct, uint64_t guest, const char* what, float want, float got);

namespace bejeweled3::sparks {
struct Spark { float x, y, vx, vy, step, alpha; uint8_t period, cel, skip; };  // skip: kept updates before its birth
inline std::vector<Spark> s_list;
inline uint32_t s_manager = 0, s_tick = 0;
// Updates not worked out yet (2026-12-19, later): up to four per frame, done in one pass over the list when it is drawn.
constexpr uint32_t kKept = 8;
inline uint32_t s_kept = 0, s_ticks[kKept];
inline void Catch(uint8_t* base);
inline uint64_t s_made = 0, s_checked = 0, s_bad = 0, s_direct = 0, s_guest = 0, s_corners = 0;

inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/nosparks.txt"); return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/sparkcheck.txt"); return on; }
inline int32_t Trunc(double v) { return int32_t(uint32_t(uint64_t(rex::ppc::fctiwz(v)))); }

// The 20 sparks of one cell: board, the bolt's place, and how far the bolt goes in x and y (its direction).
// true: done, the game's loop is skipped.
inline bool Burst(PPCContext& ctx, uint8_t* base, uint32_t board, int32_t px, int32_t py, int32_t dx, int32_t dy) {
  if (!On()) return false;
  const uint32_t manager = REX_LOAD_U32(board + 4720);
  if (!manager) return false;
  const PPCContext saved = ctx;
  if (manager != s_manager) s_list.clear(), s_kept = 0, s_manager = manager, s_tick = REX_LOAD_U32(manager + 584);
  constexpr uint32_t kState = 0x82B4EE70u, kBytes = 2500;  // the generator: 624 words and the position
  uint8_t state[kBytes];
  if (CheckOn()) std::memcpy(state, REX_RAW_ADDR(kState), kBytes);
  auto rnd = [&]() { ctx.lr = 0x82A223F0u; __imp__sub_824210B0(ctx, base); return ctx.r3.s32; };
  auto unit = [&]() { const int32_t r = rnd(); return float(double(r - r / 1000000 * 1000000 - 500000)) * blit::LF(base, 0x82277678u); };
  auto at = [&](uint32_t method) {
    ctx.r3.u64 = board; ctx.lr = 0x82A2242Cu;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(board) + method));
    return ctx.r3.s32;
  };
  const float ox = float(at(700) + px), oy = float(at(704) + py);
  const float ax = float(dx < 0 ? -dx : dx), ay = float(dy < 0 ? -dy : dy);
  const float spread = blit::LF(base, 0x82277E64u);  // 42.67
  for (int i = 0; i < 20; ++i) {
    Spark s;
    const int32_t r = rnd();
    s.period = uint8_t(r - r / 4 * 4 + 3);
    rnd(); rnd();  // the maker's own speeds, replaced below
    s.x = float(double(ax * unit()) * double(spread) + double(ox));
    s.y = float(double(ay * unit()) * double(spread) + double(oy));
    s.vx = float(Trunc((double(ay) + 0.5) * double(unit()) * 10.0));
    s.vy = float(Trunc((double(ax) + 0.5) * double(unit()) * 10.0));
    s.step = 1.0f / float(s.period);
    s.alpha = 1.0f;
    s.cel = 0;
    s.skip = uint8_t(s_kept);
    s_list.push_back(s);
  }
  s_made += 20;
  if (CheckOn()) std::memcpy(REX_RAW_ADDR(kState), state, kBytes);
  ctx = saved;
  return !CheckOn();
}

// one update of the manager (+584: its count of updates, already stepped)
inline void Step(uint8_t* base, uint32_t manager) {
  if (manager != s_manager || s_list.empty()) return;
  const uint32_t tick = REX_LOAD_U32(manager + 584);
  if (tick < s_tick) { s_list.clear(); s_kept = 0; return; }  // another manager in the same place
  s_tick = tick;
  s_ticks[s_kept++] = tick;
  if (s_kept == kKept) Catch(base);
}

// The kept updates, spark by spark: a spark depends on nothing but itself, so the order does not matter.
inline void Catch(uint8_t* base) {
  if (!s_kept) return;
  const float drag = blit::LF(base, 0x82277BFCu), fade = blit::LF(base, 0x82277A10u);  // 0.98, -0.01
  bool turn[kKept][7];  // does a picture of this length change in that update?
  for (uint32_t k = 0; k < s_kept; ++k)
    for (uint32_t p = 0; p < 7; ++p) turn[k][p] = p >= 3 && s_ticks[k] % p == 0;
  const uint32_t kept = s_kept;
  size_t n = 0;
  for (size_t i = 0; i < s_list.size(); ++i) {
    Spark s = s_list[i];
    const double step = double(s.step);
    bool over = false;
    for (uint32_t k = s.skip; k < kept; ++k) {
      s.x = float(double(s.vx) * step + double(s.x));
      s.y = float(double(s.vy) * step + double(s.y));
      s.vx *= drag;
      s.vy *= drag;
      if (!turn[k][s.period]) continue;
      s.alpha += fade;
      if (++s.cel == 14) { over = true; break; }
    }
    if (over) continue;
    s.skip = 0;
    s_list[n++] = s;
  }
  s_list.resize(n);
  s_kept = 0;
}

inline void Compare(uint8_t* base, uint32_t manager) {
  size_t k = 0;
  for (uint32_t at = REX_LOAD_U32(manager + 164 + 16 * 13), end = REX_LOAD_U32(manager + 168 + 16 * 13); at != end; at += 4) {
    const uint32_t e = REX_LOAD_U32(at);
    if (REX_LOAD_U8(e + 448)) continue;
    ++s_checked;
    const char* what = nullptr;
    float want = 0, got = 0;
    auto eq = [&](const char* name, float a, float b) { if (!what && !(a == b)) what = name, want = a, got = b; };
    if (k >= s_list.size()) { what = "one too few"; want = float(k); got = float(s_list.size()); }
    else {
      const Spark& s = s_list[k++];
      eq("period", float(REX_LOAD_U32(e + 408)), s.period);
      eq("x", blit::LF(base, e + 16), s.x); eq("y", blit::LF(base, e + 20), s.y);
      eq("vx", blit::LF(base, e + 28), s.vx); eq("vy", blit::LF(base, e + 32), s.vy);
      eq("alpha", blit::LF(base, e + 76), s.alpha); eq("picture", float(REX_LOAD_U32(e + 60)), s.cel);
      eq("size", blit::LF(base, e + 88), 1.0f); eq("layer", REX_LOAD_U8(e + 12), 0.0f); eq("colour", float(REX_LOAD_U32(e + 112) + REX_LOAD_U32(e + 116) + REX_LOAD_U32(e + 120)), 765.0f);
    }
    if (what && ++s_bad <= 12) Bj3SparksReport(s_made, s_checked, s_bad, uint32_t(s_list.size()), s_direct, s_guest, what, want, got);
  }
  if (k < s_list.size() && ++s_bad <= 12) Bj3SparksReport(s_made, s_checked, s_bad, uint32_t(s_list.size()), s_direct, s_guest, "too many", float(k), float(s_list.size()));
}

inline void Draw(PPCContext& ctx, uint8_t* base, uint32_t manager, uint32_t g, uint32_t layer) {
  if (manager != s_manager || s_list.empty() || (layer & 0xFF) != 0) return;
  Catch(base);
  if (s_list.empty()) return;
  if (CheckOn()) Compare(base, manager);
  const PPCContext saved = ctx;
  const uint32_t F = ctx.r1.u32 - 512;  // +80..+127 tile lookup, +128 colour, +144 rectangle, +256 vertices
  REX_STORE_U32(F, ctx.r1.u32);
  ctx.r1.u32 = F;
  const uint32_t img = REX_LOAD_U32(0x82FADCF4u), dst = REX_LOAD_U32(g + 112), clip = g + 32, helper = REX_LOAD_U32(0x82FB23F4u);
  const int32_t cols = int32_t(REX_LOAD_U32(img + 56)), w = int32_t(REX_LOAD_U32(img + 44)) / cols, h = int32_t(REX_LOAD_U32(img + 48)) / int32_t(REX_LOAD_U32(img + 52));
  const float k = float(int32_t(REX_LOAD_U32(REX_LOAD_U32(0x82FB23DCu) + 2160)));
  const float px = blit::LF(base, 0x82277660u + 364), visible = blit::LF(base, manager + 580);  // 1/1200
  const int32_t cx = int32_t(REX_LOAD_U32(clip)), cy = int32_t(REX_LOAD_U32(clip + 4));
  const float cl = float(cx), cr = float(cx + int32_t(REX_LOAD_U32(clip + 8))), ct = float(cy), cb = float(cy + int32_t(REX_LOAD_U32(clip + 12)));
  const int32_t gix = Trunc(blit::LF(base, g + 8)), giy = Trunc(blit::LF(base, g + 12));
  const bool plain = blit::NativeOn() && !blit::g_capture && REX_LOAD_U8(helper + 8) == 0 && !(REX_LOAD_U8(helper + 9) != 0 && REX_LOAD_U32(img + 32) != 0) &&
                     blit::LF(base, g + 16) == 1.0f && blit::LF(base, g + 20) == 1.0f && w > 0 && h > 0;
  REX_STORE_U32(g + 100, 1);  // additive
  REX_STORE_U8(g + 104, 1);   // with a colour
  struct Uv { uint8_t state; uint32_t uv[8]; } uv[14] = {};
  uint32_t tex = 0, src = 0;
  bool ready = false;
  for (int i = 0; i < 4; ++i) REX_STORE_U32(F + 128 + 4 * i, 255);
  int32_t alpha_set = -1;
  for (const Spark& s : s_list) {
    const int32_t x = -(w / 2) + Trunc(float(s.x * k) * px), y = Trunc(float(s.y * k) * px) - h / 2;
    const int32_t alpha = Trunc((visible * (s.alpha > 1.0f ? 1.0f : s.alpha)) * 255.0f);
    if (alpha != alpha_set) {
      REX_STORE_U32(F + 140, uint32_t(alpha));
      ctx.r3.u64 = g; ctx.r4.u64 = F + 128; ctx.lr = 0x829DFEF4u;
      sub_8240BB58(ctx, base);
      alpha_set = alpha;
    }
    if (ready) {
      Uv& c = uv[s.cel];
      if (c.state == 0) {
        c.state = 2;
        REX_STORE_U32(F + 96, uint32_t(w)); REX_STORE_U32(F + 100, uint32_t(h));
        blit::TileLookup(ctx, base, src, img, (s.cel % cols) * w, s.cel / cols * h, F);
        if (ctx.r3.u32 == tex && int32_t(REX_LOAD_U32(F + 96)) == w && int32_t(REX_LOAD_U32(F + 100)) == h) {
          const uint32_t u0 = REX_LOAD_U32(F + 120), u1 = REX_LOAD_U32(F + 112), v0 = REX_LOAD_U32(F + 116), v1 = REX_LOAD_U32(F + 104);
          const uint32_t U[4] = {u0, u1, u0, u1}, V[4] = {v0, v0, v1, v1}, Q = F + 256;
          for (int i = 0; i < 4; ++i) { REX_STORE_U32(Q + 32 * i + 24, U[i]); REX_STORE_U32(Q + 32 * i + 28, V[i]); }
          blit::UvApply(base, REX_LOAD_U32(dst + 116), Q);
          for (int i = 0; i < 4; ++i) std::memcpy(c.uv + 2 * i, REX_RAW_ADDR(Q + 32 * i + 24), 8);
          c.state = 1;
        }
      }
      const float off = blit::LF(base, dst + 4);
      const float l = float(gix + x) + off, t = float(giy + y) + off, r = l + float(w), b = t + float(h);
      if (c.state == 1 && l >= cl && r < cr && t >= ct && b < cb) {
        if (REX_LOAD_U32(dst + 92) - REX_LOAD_U32(dst + 88) < 6) {
          ctx.r3.u64 = dst; ctx.lr = 0x8256573Cu;
          REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
        }
        const uint32_t n = REX_LOAD_U32(dst + 88);
        const float z = blit::LF(base, REX_LOAD_U32(REX_LOAD_U32(REX_LOAD_U32(dst + 116) + 488) + 144) + 32);
        const uint32_t col = ((REX_LOAD_U32(g + 76) & 0xFF) << 24) | ((REX_LOAD_U32(g + 64) & 0xFF) << 16) | ((REX_LOAD_U32(g + 68) & 0xFF) << 8) | (REX_LOAD_U32(g + 72) & 0xFF);
        const float X[4] = {l, r, l, r}, Y[4] = {t, t, b, b};
        uint8_t* const to = reinterpret_cast<uint8_t*>(REX_RAW_ADDR(REX_LOAD_U32(dst + 84) + 32 * n));
        blit::PutQuad(to, X, Y, z, 1.0f, col, c.uv);
        if (CheckOn() && s_direct % 7 == 0 && n + 18 < REX_LOAD_U32(dst + 92)) {  // the game draws it instead: the same six corners?
          uint8_t mine[192];
          std::memcpy(mine, to, 192);
          std::memset(to, 0, 192);
          const uint32_t R = F + 144;
          REX_STORE_U32(R, uint32_t(x)); REX_STORE_U32(R + 4, uint32_t(y)); REX_STORE_U32(R + 8, uint32_t(w)); REX_STORE_U32(R + 12, uint32_t(h));
          ctx.r3.u64 = g; ctx.r4.u64 = img; ctx.r5.u64 = R; ctx.r6.u64 = s.cel; ctx.lr = 0x829DFFF4u;
          sub_829CB120(ctx, base);
          ++s_corners;
          const char* what = REX_LOAD_U32(dst + 88) != n + 6 ? "corners: count" : nullptr;
          float want = float(REX_LOAD_U32(dst + 88)), got = float(n + 6);
          for (uint32_t i = 0; i < 48 && !what; ++i) {
            uint32_t a, b;
            std::memcpy(&a, to + 4 * i, 4); std::memcpy(&b, mine + 4 * i, 4);
            a = __builtin_bswap32(a); b = __builtin_bswap32(b);
            if (a == b) continue;
            what = i % 8 == 4 ? "corner colour" : i % 8 < 4 ? "corner place" : "corner picture";
            std::memcpy(&want, &a, 4); std::memcpy(&got, &b, 4);
          }
          if (what && ++s_bad <= 12) Bj3SparksReport(s_made, s_checked, s_bad, uint32_t(s_list.size()), s_direct, s_guest, what, want, got);
          ++s_direct;
          continue;
        }
        REX_STORE_U32(dst + 88, n + 6);
        if (n + 9 > REX_LOAD_U32(dst + 92)) {
          ctx.r3.u64 = dst; ctx.lr = 0x82565908u;
          REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(dst) + 336));
        }
        ++s_direct;
        continue;
      }
    }
    const uint32_t R = F + 144;
    REX_STORE_U32(R, uint32_t(x)); REX_STORE_U32(R + 4, uint32_t(y)); REX_STORE_U32(R + 8, uint32_t(w)); REX_STORE_U32(R + 12, uint32_t(h));
    ctx.r3.u64 = g; ctx.r4.u64 = img; ctx.r5.u64 = R; ctx.r6.u64 = s.cel; ctx.lr = 0x829DFFF4u;
    sub_829CB120(ctx, base);
    ++s_guest;
    uint32_t data = 0;
    ready = plain && REX_LOAD_U32(g + 112) == dst && REX_LOAD_U32(REX_LOAD_U32(dst) + 332) == 0x8255F178u && REX_LOAD_U32(dst + 40) == 32 &&
            REX_LOAD_U32(dst + 92) >= 9 && REX_LOAD_U32(dst + 68) == REX_LOAD_U32(dst + 72) && blit::FastData(base, dst, img, &data);
    if (ready) {
      const uint32_t bound = blit::BoundTex(base, REX_LOAD_U32(dst + 116)), from = REX_LOAD_U32(data + 8);
      if (bound != tex || from != src) { tex = bound; src = from; for (Uv& c : uv) c.state = 0; }
    }
  }
  REX_STORE_U8(g + 104, 0);
  REX_STORE_U32(g + 100, 0);
  ctx = saved;
  static uint32_t frames = 0;
  if (++frames % 100 == 0) Bj3SparksReport(s_made, s_checked + s_corners, s_bad, uint32_t(s_list.size()), s_direct, s_guest, nullptr, 0, 0);
}
}  // namespace bejeweled3::sparks
