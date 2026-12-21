// bejeweled3-vita (apply_vita_mine_ground.py, 2026-12-20): the ground of Diamond Mine (sub_829E8610, a fifth of core 0 while playing).
// Five passes over the 64 cells: the earth, the treasures' cells, two kinds of edges (a tinted picture, then a plain one on top) and those cells' own edges.
// The game saves and restores the drawing state and works every position and colour out again for each cell, and its edges change the picture after every
// draw. Here the state is set once, a row's colour is worked out once, and the edges go out picture by picture: the same pictures at the same places, all the
// tinted ones of a pass before the plain ones. The fade at the start and end of a game stays the game's. Off: ux0:data/bejeweled3/nomineground.txt.
// 2026-12-21: a run of the same picture (only colours change in between, and a colour only goes into the vertices): the first one by the
// game's Graphics::DrawImage, the others straight to its vertex builder (plain::Verts: the same tiles, vertices and batch), without the
// device state calls the first one has just made (ready check, image data, draw mode, filter). Off: nogroundfast.txt. Check:
// groundcheck.txt (every 5th such picture is drawn again by the game's path in the same place of the batch, and the bytes compared).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "bj3_plainblit_native.h"

REX_EXTERN(sub_829E7728);  // the colour of a row
REX_EXTERN(sub_8240D810);  // Graphics::DrawImage(image, x, y)
REX_EXTERN(sub_8240BB58);  // Graphics::SetColor
REX_EXTERN(sub_82409EC8);  // Graphics::Translate
REX_EXTERN(sub_8240F188);  // Graphics::PushState
REX_EXTERN(sub_8240F248);  // Graphics::PopState
REX_EXTERN(sub_8240B280);  // Graphics::SetClipRect
REX_EXTERN(sub_8240B200);  // Graphics::ClearClipRect

void Bj3GroundFastReport(uint64_t fast, uint64_t slow, uint64_t checked, uint64_t bad);  // bejeweled3_frame_hooks.cpp

namespace bejeweled3::mineground {
inline uint64_t s_fast = 0, s_slow = 0, s_tries = 0, s_checked = 0, s_bad = 0;
inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool FastOn() { static const bool on = !Exists("ux0:data/bejeweled3/nogroundfast.txt"); return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/groundcheck.txt"); return on; }
inline bool On() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nomineground.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
// mine: the mode, g: where to draw, frame: the function's own stack (a place for one colour)
inline bool Ground(PPCContext& ctx, uint8_t* base, uint32_t mine, uint32_t g, uint32_t frame) {
  if (!On() || REX_LOAD_U8(frame + 80)) return false;
  constexpr uint32_t kOffsets = 0x82FAF990u, kImages = 0x82B037F0u, kPlain = 0x82AD3C1Cu;       // by picture number; the colour that needs no tint
  constexpr uint32_t kSides = 0x82B10198u, kBase = 0x82B101B8u, kTop3 = 0x82B101C8u, kTop2 = 0x82B101D8u, kOwnSides = 0x82B10180u, kOwn = 0x82B10190u;
  const PPCContext saved = ctx;
  const uint32_t board = REX_LOAD_U32(mine + 260), app = REX_LOAD_U32(0x82FB0000u + 9180), colour = frame + 432;
  const int32_t h = int32_t(REX_LOAD_U32(app + 2160));
  const float fh = float(h), unit = [&] { const uint32_t v = REX_LOAD_U32(0x82277660u + 364); float f; std::memcpy(&f, &v, 4); return f; }();
  auto lf = [&](uint32_t a) { const uint32_t v = REX_LOAD_U32(a); float f; std::memcpy(&f, &v, 4); return f; };
  auto off = [&](uint32_t id, uint32_t c) { const uint32_t p = REX_LOAD_U32(kOffsets + 4 * id); return p ? float(int32_t(REX_LOAD_U32(p + c))) : 0.0f; };
  auto image = [&](uint32_t id) { return id == ~0u ? 0u : REX_LOAD_U32(REX_LOAD_U32(kImages + 4 * id)); };
  auto place = [&](float at) { return int32_t(at * fh * unit); };

  struct Cell { uint32_t gem; int32_t col, row; float x, y; uint8_t tint, own; };
  static Cell cells[64];
  uint32_t n = 0;
  uint32_t rows[2][16][4];  // the colour of each row, once as it is and once for the lit part
  uint8_t have[2][16] = {}, tint[2][16] = {};
  float bx = 0.0f, by = 0.0f;
  uint32_t asked = 0;
  auto isGround = [&](uint32_t gem) { return (REX_LOAD_U32(gem + 584) & 0x10000u) != 0; };
  const uint32_t head = REX_LOAD_U32(mine + 508);
  for (uint32_t i = 0; i < 64; ++i) {
    const uint32_t gem = REX_LOAD_U32(board + 204 + 4 * i);
    if (!gem || !isGround(gem)) continue;
    const int32_t id = int32_t(REX_LOAD_U32(gem + 4));
    uint32_t found = head;  // the mode's own entry for this cell, by its number
    for (uint32_t p = REX_LOAD_U32(head + 4); !REX_LOAD_U8(p + 49);)
      if (int32_t(REX_LOAD_U32(p + 12)) >= id) found = p, p = REX_LOAD_U32(p); else p = REX_LOAD_U32(p + 8);
    if (found == head || id < int32_t(REX_LOAD_U32(found + 12))) continue;
    const int32_t row = int32_t(REX_LOAD_U32(gem + 12));
    if (uint32_t(row) > 15) { ctx = saved; return false; }
    if (const uint32_t of = REX_LOAD_U32(gem); of != asked) {
      asked = of;
      const uint32_t vt = REX_LOAD_U32(of);
      ctx.r3.u64 = of, ctx.lr = 0x829E8A28u;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(vt + 700));
      bx = float(ctx.r3.s32);
      ctx.r3.u64 = of, ctx.lr = 0x829E8A28u;
      REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(vt + 704));
      by = float(ctx.r3.s32);
    }
    cells[n++] = Cell{gem, int32_t(REX_LOAD_U32(gem + 8)), row, bx + lf(gem + 16), by + lf(gem + 20), 0, REX_LOAD_U8(found + 40)};
  }
  // the colour now in the Graphics, so that it is handed over only when it changes
  const uint32_t white[4] = {255, 255, 255, 255}, lit[4] = {160, 160, 160, 255};
  uint32_t now[4] = {~0u, 0, 0, 0};
  auto set = [&](const uint32_t* c, bool tinted) {
    REX_STORE_U8(g + 104, tinted);
    if (std::memcmp(now, c, 16) == 0) return;
    std::memcpy(now, c, 16);
    for (int i = 0; i < 4; ++i) REX_STORE_U32(colour + 4 * i, c[i]);
    ctx.r3.u64 = g, ctx.r4.u64 = colour, ctx.lr = 0x829E89B4u;
    sub_8240BB58(ctx, base);
  };
  auto rowColour = [&](int32_t row, uint32_t lights) -> const uint32_t* {
    uint32_t* c = rows[lights][row];
    if (!have[lights][row]) {
      have[lights][row] = 1;
      ctx.r3.u64 = mine, ctx.r4.s64 = row, ctx.r5.u64 = lights, ctx.lr = 0x829E8998u;
      sub_829E7728(ctx, base);
      const uint32_t v = ctx.r3.u32;
      c[0] = v >> 16 & 255, c[1] = v >> 8 & 255, c[2] = v & 255, c[3] = v >> 24 ? v >> 24 : 255;
      for (int i = 0; i < 4; ++i) tint[lights][row] |= c[i] != REX_LOAD_U32(kPlain + 4 * i);
    }
    return c;
  };
  auto slow = [&](uint32_t img, int32_t px, int32_t py) {
    ctx.r3.u64 = g, ctx.r4.u64 = img, ctx.r5.s64 = px, ctx.r6.s64 = py, ctx.lr = 0x829E8B24u;
    sub_8240D810(ctx, base);
  };
  // The fast way needs what sub_8240D810 -> sub_82567548 -> sub_82567320 does there to be the plain native's own path (plainblit_native_block.h).
  const uint32_t dst = REX_LOAD_U32(g + 112);
  const bool fastable = FastOn() && plain::On() && blit::LF(base, g + 16) == 1.0f && blit::LF(base, g + 20) == 1.0f &&
                        REX_LOAD_U32(REX_LOAD_U32(dst) + 52) == 0x82567548u;
  uint32_t ready = 0, src = 0;  // the picture whose device state the last draw set (0: none), its texture source
  auto draw = [&](uint32_t img, float x, float y) {
    const int32_t px = place(x), py = place(y);
    // sub_8240D810's unscaled path: the place, the clip (822DAE88), then the device call vt+16 (none when plain skips it too)
    const bool same = fastable && img && img == ready && REX_LOAD_U32(dst + 68) == REX_LOAD_U32(dst + 72) &&
                      REX_LOAD_U32(REX_LOAD_U32(dst) + 16) == 0x8255F700u && REX_LOAD_U32(g + 116) == REX_LOAD_U32(dst + 120);
    if (!same) {
      ready = 0;
      const uint32_t before = REX_LOAD_U32(dst + 88);
      slow(img, px, py);
      uint32_t data = 0;
      // the picture's state is set when its vertices went into the batch by plain's path
      if (fastable && img && REX_LOAD_U32(dst + 88) != before && REX_LOAD_U32(dst + 68) == REX_LOAD_U32(dst + 72) &&
          blit::FastData(base, dst, img, &data))
        ready = img, src = REX_LOAD_U32(data + 8);
      ++s_slow;
      return;
    }
    const int32_t x0 = plain::Trunc(blit::LF(base, g + 8)) + px, y0 = plain::Trunc(blit::LF(base, g + 12)) + py;
    const int32_t w = int32_t(REX_LOAD_U32(img + 44)), h = int32_t(REX_LOAD_U32(img + 48));
    int32_t c[4];
    plain::LoadRect(base, g + 32, c);
    const int32_t l = x0 > c[0] ? x0 : c[0], t = y0 > c[1] ? y0 : c[1];
    const int32_t r = x0 + w < c[0] + c[2] ? x0 + w : c[0] + c[2];
    const int32_t b = y0 + h < c[1] + c[3] ? y0 + h : c[1] + c[3];
    if (r - l <= 0 || b - t <= 0) return;
    const int32_t rc[4] = {l - x0, t - y0, r - l, b - t};
    // sub_8240BB08: the colour to draw with
    const uint32_t stk0 = REX_LOAD_U32(g + 48), stk1 = REX_LOAD_U32(g + 52);
    const bool pushed = (int32_t(stk1 - stk0) >> 4) != 0, colorize = REX_LOAD_U8(g + 104) != 0;
    const uint32_t colp = pushed ? (colorize ? g + 64 : stk1 - 16) : (colorize ? g + 80 : 0x82AD3C1Cu);
    const uint32_t color = (REX_LOAD_U32(colp + 12) << 24) | (uint32_t(REX_LOAD_U8(colp + 3)) << 16) |
                           (uint32_t(REX_LOAD_U8(colp + 7)) << 8) | REX_LOAD_U8(colp + 11);
    const uint32_t n0 = REX_LOAD_U32(dst + 88);
    const bool check = CheckOn() && ++s_tries % 5 == 0 && n0 + 48 < REX_LOAD_U32(dst + 92);
    plain::Verts(ctx, base, src, dst, img, float(l), float(t), rc, color);
    ++s_fast;
    if (check) {  // the game's path again over the same place of the batch: the same bytes?
      const uint32_t n1 = REX_LOAD_U32(dst + 88), at = REX_LOAD_U32(dst + 84) + 32 * n0, bytes = 32 * (n1 - n0);
      static uint8_t mine[32 * 48];
      if (n1 > n0 && bytes <= sizeof mine) {
        ++s_checked;
        std::memcpy(mine, REX_RAW_ADDR(at), bytes);
        REX_STORE_U32(dst + 88, n0);
        slow(img, px, py);
        if (REX_LOAD_U32(dst + 88) != n1 || std::memcmp(mine, REX_RAW_ADDR(at), bytes) != 0) {
          if (++s_bad <= 8) Bj3GroundFastReport(s_fast, s_slow, s_checked, s_bad);
        }
      }
    }
  };
  // every picture's place is given from the place of picture 2084
  const uint32_t from = REX_LOAD_U32(kOffsets + 4 * 2084);
  // the clip is set from outside this shift, as the game does
  auto enter = [&] {
    ready = 0;
    ctx.r3.u64 = g, ctx.lr = 0x829E8914u;
    sub_8240F188(ctx, base);
    ctx.r3.u64 = g;
    ctx.r4.s64 = from ? h * int32_t(REX_LOAD_U32(from)) / -1200 : 0, ctx.r5.s64 = from ? h * int32_t(REX_LOAD_U32(from + 4)) / -1200 : 0;
    ctx.lr = 0x829E8938u;
    sub_82409EC8(ctx, base);
  };
  auto leave = [&] {
    ready = 0;
    ctx.r3.u64 = g, ctx.lr = 0x829E92D4u;
    sub_8240F248(ctx, base);
    now[0] = ~0u;  // the colour from before
  };

  const uint32_t lights = REX_LOAD_U8(board + 13060) ? 2 : 1;
  const uint32_t earth = REX_LOAD_U32(0x82FB0000u - 6940), treasure = image(2100);
  const float ex = off(2084, 0), ey = off(2084, 4), tx = off(2100, 0), ty = off(2100, 4);
  // which of a cell's edges are open: the sides (passes 2, 3) and the treasure's own two (pass 4)
  static uint8_t open[64], own[64];
  auto at = [&](const Cell& c, uint32_t side, uint32_t& other) {
    const int32_t x = c.col + int32_t(REX_LOAD_U32(side)), y = c.row + int32_t(REX_LOAD_U32(side + 4));
    if (x < 0 || x >= 8 || y < 0 || y >= 8) return false;
    other = REX_LOAD_U32(board + 204 + 4 * (y * 8 + x));
    return true;
  };
  for (uint32_t k = 0; k < n; ++k) {
    open[k] = own[k] = 0;
    uint32_t other = 0;
    for (uint32_t i = 0; i < 4; ++i)
      if (!(cells[k].own && i == 3) && at(cells[k], kSides + 8 * i, other) && !(other && isGround(other))) open[k] |= 1u << i;
    for (uint32_t i = 0; i < 2; ++i)
      if (!at(cells[k], kOwnSides + 8 * i, other) || (other && !isGround(other))) own[k] |= 1u << i;
  }
  for (uint32_t pass = 0; pass < 5; ++pass)
    for (uint32_t lightsNow = 0; lightsNow < lights; ++lightsNow) {
      ctx.r3.u64 = g;
      if (lightsNow) {  // only the strip the light falls on
        ctx.r4.u64 = 0;
        ctx.r5.s64 = int32_t(REX_LOAD_U32(mine + 1472) + REX_LOAD_U32(board + 11700) + 75 + 774) * h / 1200;
        ctx.r6.u64 = REX_LOAD_U32(app + 252) << 1, ctx.r7.s64 = h * 266 / 1200, ctx.lr = 0x829E88C4u;
        sub_8240B280(ctx, base);
      } else {
        ctx.lr = 0x829E88CCu;
        sub_8240B200(ctx, base);
      }
      enter();
      if (pass == 0) {
        for (uint32_t k = 0; k < n; ++k) {
          const uint32_t* c = rowColour(cells[k].row, lightsNow);
          set(c, tint[lightsNow][cells[k].row]);
          draw(earth, cells[k].x + ex, cells[k].y + ey);
        }
      } else if (pass == 1 || pass == 4) {
        set(lightsNow ? lit : white, lightsNow != 0);
        for (uint32_t twice = 0; twice < lights; ++twice)  // the game's list holds each of these cells once for every part it draws
          for (uint32_t i = 0; i < (pass == 1 ? 1u : 2u); ++i) {
            const uint32_t id = pass == 1 ? 2100 : REX_LOAD_U32(kOwn + 4 * i), img = pass == 1 ? treasure : image(id);
            const float ox = pass == 1 ? tx : off(id, 0), oy = pass == 1 ? ty : off(id, 4);
            for (uint32_t k = 0; k < n; ++k)
              if (cells[k].own && (pass == 1 || (own[k] >> i & 1))) draw(img, cells[k].x + ox, cells[k].y + oy);
          }
      } else {
        for (uint32_t top = 0; top < 2; ++top)
          for (uint32_t i = 0; i < 4; ++i) {
            const uint32_t id = REX_LOAD_U32((top ? (pass == 2 ? kTop2 : kTop3) : kBase) + 4 * i);
            if (top && id == ~0u) continue;
            const uint32_t img = image(id);
            const float ox = id == ~0u ? 0.0f : off(id, 0), oy = id == ~0u ? 0.0f : off(id, 4);
            const float dx = float(int32_t(REX_LOAD_U32(kSides + 8 * i)) * 128), dy = float(int32_t(REX_LOAD_U32(kSides + 8 * i + 4)) * 128);
            for (uint32_t k = 0; k < n; ++k) {
              if (!(open[k] >> i & 1)) continue;
              const uint32_t* c = rowColour(cells[k].row, lightsNow);
              set(top ? white : c, tint[lightsNow][cells[k].row]);
              draw(img, cells[k].x + dx + ox, cells[k].y + dy + oy);
            }
          }
      }
      leave();
    }
  ctx = saved;
  static uint32_t frames = 0;
  if (++frames % 600 == 0) Bj3GroundFastReport(s_fast, s_slow, s_checked, s_bad);
  return true;
}
}  // namespace bejeweled3::mineground
