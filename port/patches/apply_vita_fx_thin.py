#!/usr/bin/env python3
"""Board effect sprite thinning (2026-12-18, NATIVE_GFX_PLAN.md status log; the user allowed thinning costly decorative
drawing: the target is 60 fps, not more).

The board effects manager's list draw 829E0E60 (vt+328, lists 3..6) draws the flame-gem auras: ~500 sprites a frame
on a board with two flame gems (lists 5 and 6), ~30 us each. With thinning on, lists 5 and 6 draw a fixed half of
their effects or less (chosen by the effect's address, so an effect is either always or never drawn: no flicker), the
drawn ones at N/(N-1) times the alpha (capped at 255). Draw side only: the loop still runs every effect's bookkeeping (the gem-follow position
offset before the draw and its restore after it); only the two draw calls (829500E0 at 0x829E10EC, 829CB820 at
0x829E1234) are skipped. Spawning, update and the RNG are untouched.
ux0:data/bejeweled3/fxthin.txt (read once): "N5 N6" = skip 1 in N of list 5 / 6, "0 0" = off; no file = "3 3"
(default; "2 2" left visible gaps in the aura outline, c22xc). Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, re
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fx_thin.py'
h = root / 'generated/hot/n_829E0E60.h'
s = h.read_text()
if MARK in s:
    sys.exit(0)
helper = r'''namespace bj3fxthin {  // apply_vita_fx_thin.py
// ux0:data/bejeweled3/fxthin.txt: "N5 N6" = skip 1 in N of list 5 / list 6 (0 = draw all); no file or an empty
// one = "3 3" (the default chosen 2026-12-18: close to the original on screenshots; 15.9 -> 17.0 fps, ~4 ms a frame, with two flame gems, one run each).
inline uint32_t g_n[7] = {};
inline bool g_read = false;
inline void Read() {
  g_read = true;
  g_n[5] = g_n[6] = 3;
  FILE* f = std::fopen("ux0:data/bejeweled3/fxthin.txt", "rb");
  if (!f) return;
  int a = 3, b = 3;
  char buf[32] = {};
  const size_t len = std::fread(buf, 1, sizeof buf - 1, f);
  std::fclose(f);
  if (len) { a = b = 0; std::sscanf(buf, "%d %d", &a, &b); }
  g_n[5] = a >= 2 ? uint32_t(a) : 0; g_n[6] = b >= 2 ? uint32_t(b) : 0;
}
inline uint32_t N(uint32_t list) { if (!g_read) Read(); return list < 7 ? g_n[list] : 0; }
inline bool Thinned(uint32_t list) { return N(list) != 0; }
// the drawn ones carry the skipped ones' alpha: x N/(N-1), capped at 255
inline uint32_t Alpha(uint32_t list, uint32_t a) { const uint32_t n = N(list); return std::min<uint32_t>(255u, a * n / (n - 1)); }
// true: this effect is one of the 1-in-N not drawn (a fixed choice by its address)
inline bool Skip(uint32_t list, uint32_t effect) {
  const uint32_t n = N(list);
  return n != 0 && uint32_t((uint64_t(((effect >> 4) * 0x9E3779B1u)) * n) >> 32) == 0;
}
}  // namespace bj3fxthin
'''
s = s.replace('#pragma once\n', '#pragma once\n' + helper, 1)

# alpha x2 for the drawn half: after the alpha store at sp+236
a = '\tREX_STORE_D_U32(l_r1.u32, 236, l_r8.u32);\n'
if s.count(a) != 1: sys.exit('fx_thin: alpha store not found once')
s = s.replace(a, a + '\tif (bj3fxthin::Thinned(r20.u32)) REX_STORE_D_U32(l_r1.u32, 236, bj3fxthin::Alpha(r20.u32, l_r8.u32));  // ' + MARK + '\n', 1)

# the two draw calls
for target in ('__imp__sub_829500E0(ctx, base); BEJEWELED3_SYNC_IN(); }', '__imp__sub_829CB820(ctx, base); BEJEWELED3_SYNC_IN(); }'):
    if s.count(target) != 1: sys.exit(f'fx_thin: {target[:24]} not found once')
    i = s.index(target); ls = s.rindex('\n', 0, i) + 1
    line = s[ls:i + len(target)]
    s = s[:ls] + '\tif (!bj3fxthin::Skip(r20.u32, r31.u32)) ' + line.lstrip('\t') + '  // ' + MARK + s[i + len(target):]
h.write_text(s)
print('fx_thin:', h.name)
