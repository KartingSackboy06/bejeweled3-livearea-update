// bejeweled3-vita (apply_vita_char_width.py, 2026-12-20): a letter's width after another letter (ImageFont, sub_82413F98), asked for every letter of every
// wrapped text in every frame. The answer depends on the two letters, the font's size (+24), scale (+64) and its layers (list +48); it is kept per font and
// pair and used again while those are the same. Off: ux0:data/bejeweled3/nocharwidth.txt. Check: charwidthcheck.txt (both, compared, "[charwidth]").
#pragma once
#include <cstdint>
#include <cstdio>

REX_EXTERN(sub_82413F98);

namespace bejeweled3::charwidth {
inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool Get(PPCContext& ctx, uint8_t* base) {
  static const bool on = !Exists("ux0:data/bejeweled3/nocharwidth.txt"), check = Exists("ux0:data/bejeweled3/charwidthcheck.txt");
  static bool inside = false;
  if (!on || inside) return false;
  struct Entry { uint32_t font, pair, size, scale[2], node, layer, width; };
  static Entry table[1024];
  const PPCContext saved = ctx;
  const uint32_t font = ctx.r3.u32, pair = (ctx.r4.u32 & 0xFFFF) | ctx.r5.u32 << 16;
  ctx.lr = 0x82413FC0u;
  REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(REX_LOAD_U32(font) + 92));  // the font brings its layers up to date
  ctx = saved;
  const uint32_t head = REX_LOAD_U32(font + 48), node = REX_LOAD_U32(head);
  const Entry now{font, pair, REX_LOAD_U32(font + 24), {REX_LOAD_U32(font + 64), REX_LOAD_U32(font + 68)}, node, node == head ? 0 : REX_LOAD_U32(node + 12), 0};
  Entry& e = table[((font >> 4) ^ pair * 2654435761u >> 18 ^ pair) & 1023];
  const bool hit = e.font == font && e.pair == pair && e.size == now.size && e.scale[0] == now.scale[0] && e.scale[1] == now.scale[1] && e.node == node && e.layer == now.layer;
  static uint32_t hits = 0, misses = 0, bad = 0;
  ++(hit ? hits : misses);
  if (hit && !check) { ctx.r3.s64 = int32_t(e.width); return true; }
  inside = true;
  sub_82413F98(ctx, base);
  inside = false;
  if (hit && e.width != ctx.r3.u32) ++bad;
  e = now, e.width = ctx.r3.u32;
  if (check && (hits + misses) % 20000 == 0) std::fprintf(stderr, "[charwidth] %u again, %u new, %u wrong\n", hits, misses, bad);
  return true;
}
}  // namespace bejeweled3::charwidth
