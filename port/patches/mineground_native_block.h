// bejeweled3-vita (apply_vita_mine_ground.py, 2026-12-20): the ground of Diamond Mine (sub_829E8610, a fifth of core 0 while playing).
// Five passes over the 64 cells: the earth, the treasures' cells, two kinds of edges (a tinted picture, then a plain one on top) and those cells' own edges.
// The game saves and restores the drawing state and works every position and colour out again for each cell, and its edges change the picture after every
// draw. Here the state is set once, a row's colour is worked out once, and the edges go out picture by picture: the same pictures at the same places, all the
// tinted ones of a pass before the plain ones. The fade at the start and end of a game stays the game's. Off: ux0:data/bejeweled3/nomineground.txt.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(sub_829E7728);  // the colour of a row
REX_EXTERN(sub_8240D810);  // Graphics::DrawImage(image, x, y)
REX_EXTERN(sub_8240BB58);  // Graphics::SetColor
REX_EXTERN(sub_82409EC8);  // Graphics::Translate
REX_EXTERN(sub_8240F188);  // Graphics::PushState
REX_EXTERN(sub_8240F248);  // Graphics::PopState
REX_EXTERN(sub_8240B280);  // Graphics::SetClipRect
REX_EXTERN(sub_8240B200);  // Graphics::ClearClipRect

namespace bejeweled3::mineground {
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
  auto draw = [&](uint32_t img, float x, float y) {
    ctx.r3.u64 = g, ctx.r4.u64 = img, ctx.r5.s64 = place(x), ctx.r6.s64 = place(y), ctx.lr = 0x829E8B24u;
    sub_8240D810(ctx, base);
  };
  // every picture's place is given from the place of picture 2084
  const uint32_t from = REX_LOAD_U32(kOffsets + 4 * 2084);
  // the clip is set from outside this shift, as the game does
  auto enter = [&] {
    ctx.r3.u64 = g, ctx.lr = 0x829E8914u;
    sub_8240F188(ctx, base);
    ctx.r3.u64 = g;
    ctx.r4.s64 = from ? h * int32_t(REX_LOAD_U32(from)) / -1200 : 0, ctx.r5.s64 = from ? h * int32_t(REX_LOAD_U32(from + 4)) / -1200 : 0;
    ctx.lr = 0x829E8938u;
    sub_82409EC8(ctx, base);
  };
  auto leave = [&] {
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
  return true;
}
}  // namespace bejeweled3::mineground
