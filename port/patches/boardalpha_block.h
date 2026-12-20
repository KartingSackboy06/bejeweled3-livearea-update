// bejeweled3-vita (apply_vita_board_alpha.py, 2026-12-19): the board's opacity sub_82A0F718 (board r3 -> f1) goes through two
// virtual calls and a curve, and every gem asks for it several times while the board is drawn (sub_82A26FE8). Drawing updates
// nothing, so within one board drawing the first answer is kept. Outside a drawing the game's code runs as always.
// Off: ux0:data/bejeweled3/noboardalpha.txt. Check: alphacheck.txt runs the game's code every time and compares.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

void Bj3BoardAlphaReport(uint64_t kept, uint64_t bad, uint64_t want, uint64_t got);

namespace bejeweled3::boardalpha {
inline bool Exists(const char* p) { std::FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/noboardalpha.txt"); return on; }
inline bool CheckOn() { static const bool on = Exists("ux0:data/bejeweled3/alphacheck.txt"); return on; }
inline int g_depth = 0;         // inside a board drawing
inline uint32_t g_board = 0;    // the board g_value belongs to, 0 = none yet
inline double g_value = 0;
inline bool g_inside = false;
struct Scope {
  Scope() { ++g_depth; g_board = 0; }
  ~Scope() { --g_depth; g_board = 0; }
};
template <class Run>
inline bool Hook(PPCContext& ctx, Run run) {
  if (g_inside || g_depth == 0 || !On()) return false;
  const uint32_t board = ctx.r3.u32;
  const bool known = g_board == board;
  if (known && !CheckOn()) { ctx.f1.f64 = g_value; return true; }
  g_inside = true;
  run();
  g_inside = false;
  if (known) {
    static uint64_t kept = 0, bad = 0;
    uint64_t want, got;
    std::memcpy(&want, &ctx.f1.f64, 8);
    std::memcpy(&got, &g_value, 8);
    ++kept;
    if (want != got && ++bad <= 30) Bj3BoardAlphaReport(kept, bad, want, got);
    if (kept % 50000 == 0) Bj3BoardAlphaReport(kept, bad, 0, 0);
  }
  g_board = board;
  g_value = ctx.f1.f64;
  return true;
}
}  // namespace bejeweled3::boardalpha
