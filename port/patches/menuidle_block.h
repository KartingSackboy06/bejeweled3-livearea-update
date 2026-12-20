// bejeweled3-vita (apply_vita_menu_idle.py, 2026-12-19): the main menu stays in the widget tree during play, and its
// Update (sub_82990EB8: eight buttons, rotation, some thirty curves) ran twice a frame although nothing of it was drawn
// (6-9 % of the main thread). While its Draw (sub_8298C588) has not run for kLinger updates, one update in kEvery runs;
// the first Draw puts it back to every update. A left-out update still counts the
// widget's update counter (+36), the one word that changes while hidden.
// Off: ux0:data/bejeweled3/nomenuidle.txt. Check: menucheck.txt (every update runs; reports which words of the menu and
// its ten buttons the left-out ones would have changed).
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

void Bj3MenuIdleReport(uint64_t updates, uint64_t idle, const char* words);

namespace bejeweled3::menuidle {
constexpr uint32_t kLinger = 120, kEvery = 8;
inline uint32_t g_since_draw = 0;
inline bool g_inside = false;
inline bool Exists(const char* p) { FILE* f = std::fopen(p, "rb"); if (f) std::fclose(f); return f != nullptr; }
inline bool On() { static const bool on = !Exists("ux0:data/bejeweled3/nomenuidle.txt"); return on; }
inline bool Check() { static const bool on = Exists("ux0:data/bejeweled3/menucheck.txt"); return on; }
inline void Drawn() { g_since_draw = 0; }

constexpr uint32_t kObjects = 11, kWords = 420;  // the menu, +172..+200 (8 buttons), +1372, +1376
// true: leave this update out. run(): the game's own update, for the check
template <class Run>
inline bool Hook(PPCContext& ctx, uint8_t* base, Run run) {
  if (g_inside || !On()) return false;
  const uint32_t n = ++g_since_draw;
  static uint64_t updates = 0, idle = 0;
  ++updates;
  if (n <= kLinger || n % kEvery == 0) return false;
  ++idle;
  if (!Check()) {  // the only word a hidden update changes (menucheck): its counter, which is also a clock for curves
    REX_STORE_U32(ctx.r3.u32 + 36, REX_LOAD_U32(ctx.r3.u32 + 36) + 1);
    return true;
  }
  static uint32_t was[kObjects][kWords], hits[kObjects][kWords];
  const uint32_t menu = ctx.r3.u32;
  uint32_t obj[kObjects];
  obj[0] = menu;
  for (uint32_t i = 0; i < 8; ++i) obj[1 + i] = REX_LOAD_U32(menu + 172 + 4 * i);
  obj[9] = REX_LOAD_U32(menu + 1372);
  obj[10] = REX_LOAD_U32(menu + 1376);
  for (uint32_t o = 0; o < kObjects; ++o)
    for (uint32_t w = 0; w < kWords; ++w) was[o][w] = REX_LOAD_U32(obj[o] + 4 * w);
  g_inside = true;
  run();
  g_inside = false;
  for (uint32_t o = 0; o < kObjects; ++o)
    for (uint32_t w = 0; w < kWords; ++w) hits[o][w] += was[o][w] != REX_LOAD_U32(obj[o] + 4 * w);
  if (idle % 1000 == 0) {
    char text[1500];
    int at = 0;
    text[0] = 0;
    for (uint32_t o = 0; o < kObjects; ++o)
      for (uint32_t w = 0; w < kWords && at < 1440; ++w)
        if (hits[o][w]) at += std::snprintf(text + at, sizeof text - at, " %u+%u:%u", unsigned(o), unsigned(4 * w), unsigned(hits[o][w]));
    Bj3MenuIdleReport(updates, idle, text);
  }
  return true;
}
}  // namespace bejeweled3::menuidle
