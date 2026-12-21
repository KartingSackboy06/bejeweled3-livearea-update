// bejeweled3-vita (apply_vita_rock_spray.py, 2026-12-21): fewer rock and gravel pieces when Diamond Mine breaks a block.
// sub_829E7F30 throws 3-4 pieces (25-34 for a big block) through sub_829E7E20 (this r3, x r4, y r5, picture r6, speed f1):
// each piece is an effect of kind 18 (a 2x2 sheet of chunks) that flies, falls and leaves at the bottom of the screen;
// a few blocks at once make 100-230 of them, each moved and drawn by the game's own code.
// Here only one piece in N is made. For the others only the two random numbers the game draws for a piece are drawn, by the
// game's own functions and in the same order: the angle (sub_8294F9F0) and the chunk (sub_824210C0(4)). Kind 18's constructor
// (sub_829D9B00, default case), its update (bj3_debris_native.h) and the effects draw call no random numbers, so the random
// sequence and the game stay the same; the pieces are not built and removed again (100-230 objects in one frame before).
// Visual only. ux0:data/bejeweled3/rockfx.txt: N (1 = all pieces, 0 = none); default 8 (4 and 6 were still a bit much on the
// Vita). Off: norockfx.txt (same as 1).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>

REX_EXTERN(sub_8294F9F0);  // a random number 0..1 (one draw of the shared generator)
REX_EXTERN(sub_824210C0);  // a random number below r3

namespace bejeweled3::rockfx {
inline int Keep() {
  static const int keep = [] {
    if (std::FILE* f = std::fopen("ux0:data/bejeweled3/norockfx.txt", "rb")) { std::fclose(f); return 1; }
    int n = 8;
    if (std::FILE* f = std::fopen("ux0:data/bejeweled3/rockfx.txt", "rb")) {
      char b[16] = {};
      if (std::fgets(b, sizeof b, f) && b[0] >= '0' && b[0] <= '9') n = std::atoi(b);
      std::fclose(f);
    }
    return n;
  }();
  return keep;
}

inline uint32_t g_count = 0;

// Top of sub_829E7E20. true: the piece is left out (its random numbers drawn) and the caller goes on.
inline bool Hook(PPCContext& ctx, uint8_t* base) {
  const int keep = Keep();
  if (keep == 1) return false;
  if (keep != 0 && g_count++ % uint32_t(keep) == 0) return false;  // this one is made by the game
  const PPCContext saved = ctx;
  ctx.lr = 0x829E7E60u;
  sub_8294F9F0(ctx, base);
  ctx.r3.u64 = 4;
  ctx.lr = 0x829E7EECu;
  sub_824210C0(ctx, base);
  ctx = saved;
  return true;
}
}  // namespace bejeweled3::rockfx
