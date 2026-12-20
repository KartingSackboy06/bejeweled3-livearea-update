// bejeweled3-vita (apply_vita_fx_spawn.py, 2026-12-19): the aura effects of the special gems are thinned when they are
// born instead of when they are drawn. sub_82993608 makes 1 to 3 effects per special gem and update; every Nth one is
// not made (N = the first number of fxthin.txt, default 3, 0 = all). The drawing used to leave out the same share after
// the game had made and moved them; effects made here carry kMade, so the drawing leaves out none of them and only
// keeps the stronger alpha. Effects from anywhere else are still thinned when drawn.
// Off (thin when drawing only, as before): ux0:data/bejeweled3/nofxspawn.txt
#pragma once
#include <cstdint>
#include <cstdio>

namespace bj3fxspawn {
constexpr uint32_t kMade = 0x40000000u;  // in the effect's flags (+444; the game tests only the low bits)
inline int N() {
  static int n = -1;
  if (n >= 0) return n;
  n = 3;
  if (FILE* f = std::fopen("ux0:data/bejeweled3/fxthin.txt", "rb")) {
    char buf[32] = {};
    int a = 0;
    if (std::fread(buf, 1, sizeof buf - 1, f)) { std::sscanf(buf, "%d", &a); n = a >= 2 ? a : 0; }
    std::fclose(f);
  }
  if (FILE* f = std::fopen("ux0:data/bejeweled3/nofxspawn.txt", "rb")) { std::fclose(f); n = 0; }
  return n;
}
// true: this effect is not made
inline bool Skip() {
  static int at = 0;
  const int n = N();
  if (n == 0 || ++at < n) return false;
  at = 0;
  return true;
}
}  // namespace bj3fxspawn
