// bejeweled3-vita (apply_vita_effect_native.py, 2026-12-18): native lookup of an effect parameter by name.
//   sub_8256A718  (parameter map r3, name r4 = std::string, create r5) -> r3 = the parameter's value vector, or 0
// The map is the game's std::map<string, vector<float>>: node +0 left, +4 parent, +8 right, +12 key, +40 value, +57 nil;
// map +4 = head node. Each shader pass looks up every constant it uses here. Same search and string order (bytes as
// unsigned, then length) as sub_82560DA0 / sub_822C14F8. A name that is not in the map runs the recompiled body.
// Off when ux0:data/bejeweled3/noname.txt exists; namecheck.txt compares every answer with the recompiled body.
#pragma once
#include <cstdio>
#include <cstring>

REX_EXTERN(__imp__sub_8256A718);
void Bj3NameCheckReport(uint64_t calls, uint64_t bad, uint32_t want, uint32_t got);

namespace bejeweled3::effect {
inline bool Exists(const char* path) {
  FILE* f = std::fopen(path, "rb");
  if (f) std::fclose(f);
  return f != nullptr;
}
inline bool On() {
  static const bool on = !Exists("ux0:data/bejeweled3/noname.txt");
  return on;
}
inline bool Check() {
  static const bool on = Exists("ux0:data/bejeweled3/namecheck.txt");
  return on;
}

// std::string at guest address s: its bytes (inline below 16 bytes of capacity) and length
inline const uint8_t* Str(uint8_t* base, uint32_t s, uint32_t& len) {
  len = REX_LOAD_U32(s + 16);
  const uint32_t p = REX_LOAD_U32(s + 20) < 16 ? s : REX_LOAD_U32(s);
  return reinterpret_cast<const uint8_t*>(REX_RAW_ADDR(p));
}
inline int Compare(const uint8_t* a, uint32_t na, const uint8_t* b, uint32_t nb) {
  const uint32_t n = na < nb ? na : nb;
  const int c = n ? std::memcmp(a, b, n) : 0;
  return c ? c : (na < nb ? -1 : na > nb ? 1 : 0);
}

inline uint32_t Find(uint8_t* base, uint32_t map, uint32_t name) {
  uint32_t n = 0;
  const uint8_t* key = Str(base, name, n);
  const uint32_t head = REX_LOAD_U32(map + 4);
  uint32_t best = head, node = REX_LOAD_U32(head + 4);
  while (!REX_LOAD_U8(node + 57)) {
    uint32_t m = 0;
    const uint8_t* k = Str(base, node + 12, m);
    const int c = Compare(k, m, key, n);
    if (c == 0) return node + 40;
    if (c < 0) {
      node = REX_LOAD_U32(node + 8);
    } else {
      best = node;
      node = REX_LOAD_U32(node);
    }
  }
  (void)best;
  return 0;
}

inline bool HookFind(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint32_t got = Find(base, ctx.r3.u32, ctx.r4.u32);
  if (!got) return false;
  if (Check()) {
    static uint64_t calls = 0, bad = 0;
    __imp__sub_8256A718(ctx, base);
    ++calls;
    if (ctx.r3.u32 != got && ++bad <= 20) Bj3NameCheckReport(calls, bad, ctx.r3.u32, got);
    if (calls % 50000 == 0) Bj3NameCheckReport(calls, bad, 0, 0);
    return true;
  }
  ctx.r3.u64 = got;
  return true;
}
}  // namespace bejeweled3::effect
