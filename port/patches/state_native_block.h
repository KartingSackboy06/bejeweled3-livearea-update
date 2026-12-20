// bejeweled3-vita (apply_vita_state_native.py, 2026-12-18): the game's render state manager.
//   sub_8246C978  set one state (slot r3, value r4)          sub_825322A8 / sub_82532230  set shader constants
//   sub_8246CCB0  remember the states (stack r3)             (device r3, first register r4, floats r5, registers r6)
//   sub_8246CD00  put them back (stack r3)                   sub_8246CBD0  undo the changes since the last mark (stack r3)
//   sub_8246B3D0  send the changed states to the device (manager r3)
// Slot (148 bytes): +0 manager, +20 / +24 links of the manager's list of changed slots (both the slot itself when it is not
// in the list), +28 value, +88 value last sent, +116 function that sends it. Value: type (0 and 2 whole number, 1 float,
// 3 four floats) and four words. Manager: +4 list head (a node, so its links are at +24 and +28), +300 stack.
// Stack: +0 / +4 / +8 vector of changes (44 bytes: slot, old value, new value), +16 mark, +20 / +24 / +28 vector of marks,
// +40 / +44 stacks that still have to take over this one's changes (sub_8246C7B0).
// Off: ux0:data/bejeweled3/nostate.txt. Check: statecheck.txt predicts the result of every call and runs the recompiled and
// the native code in turn; both have to match it.
#pragma once
#include <cstdio>
#include <cstring>

REX_EXTERN(__imp__sub_8246C978);
REX_EXTERN(__imp__sub_8246CBD0);
REX_EXTERN(__imp__sub_8246B3D0);
REX_EXTERN(sub_8246C7B0);
REX_EXTERN(sub_8246BB68);
REX_EXTERN(sub_8246C4E0);
void Bj3StateReport(const char* what, uint64_t calls, uint64_t bad);
void Bj3StateNote(const char* what, uint64_t slots, uint64_t count);

namespace bejeweled3::state {
inline bool Exists(const char* path) {
  if (std::FILE* f = std::fopen(path, "rb")) { std::fclose(f); return true; }
  return false;
}
inline bool On() {
  static const bool on = !Exists("ux0:data/bejeweled3/nostate.txt");
  return on;
}
inline bool CheckOn() {
  static const bool on = Exists("ux0:data/bejeweled3/statecheck.txt");
  return on;
}

// A value as it lies in guest memory (big-endian words).
struct Value { uint32_t w[5]; };
inline Value Load(uint8_t* base, uint32_t a) { Value v; std::memcpy(&v, REX_RAW_ADDR(a), 20); return v; }
inline void Save(uint8_t* base, uint32_t a, const Value& v) { std::memcpy(REX_RAW_ADDR(a), &v, 20); }

// Float comparison on the big-endian bits: NaN is never equal, +0 equals -0.
inline bool SameFloat(uint32_t a, uint32_t b) {
  if (a == b) return (__builtin_bswap32(a) & 0x7FFFFFFFu) <= 0x7F800000u;
  return (__builtin_bswap32(a | b) & 0x7FFFFFFFu) == 0;
}
inline bool Same(const Value& a, const Value& b) {  // sub_8246B260: the type of a decides
  switch (__builtin_bswap32(a.w[0])) {
    case 0: case 2: return a.w[1] == b.w[1];
    case 1: return SameFloat(a.w[1], b.w[1]);
    case 3: return SameFloat(a.w[1], b.w[1]) && SameFloat(a.w[2], b.w[2]) && SameFloat(a.w[3], b.w[3]) && SameFloat(a.w[4], b.w[4]);
    default: return false;
  }
}

inline void Link(uint8_t* base, uint32_t manager, uint32_t slot) {  // into the list of changed slots
  if (REX_LOAD_U32(slot + 20) != slot) return;
  const uint32_t last = REX_LOAD_U32(manager + 28);
  REX_STORE_U32(slot + 20, manager + 4);
  REX_STORE_U32(slot + 24, last);
  REX_STORE_U32(last + 20, slot);
  REX_STORE_U32(manager + 28, slot);
}
inline void Unlink(uint8_t* base, uint32_t slot) {  // sub_8246B318(slot, 0)
  const uint32_t next = REX_LOAD_U32(slot + 20);
  if (next == slot) return;
  const uint32_t prev = REX_LOAD_U32(slot + 24);
  REX_STORE_U32(next + 24, prev);
  REX_STORE_U32(prev + 20, next);
  REX_STORE_U32(slot + 20, slot);
  REX_STORE_U32(slot + 24, slot);
}
inline void Announce(PPCContext& ctx, uint8_t* base, uint32_t manager) {  // the manager's virtual "about to change"
  ctx.r3.u64 = manager;
  ctx.lr = 0x8246C9B8u;
  const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(manager) + 20);
  REX_CALL_INDIRECT_FUNC(target);
}
inline void Settle(PPCContext& ctx, uint8_t* base, uint32_t stack) {
  if (REX_LOAD_U32(stack + 40) == REX_LOAD_U32(stack + 44)) return;
  ctx.r3.u64 = stack;
  ctx.lr = 0x8246C9CCu;
  sub_8246C7B0(ctx, base);
}
inline uint32_t Records(uint32_t bytes) { return (bytes >> 2) * 0xBA2E8BA3u; }  // an exact multiple of 44, divided by 44

inline void Set(PPCContext& ctx, uint8_t* base, uint32_t slot, const Value& v) {
  if (Same(v, Load(base, slot + 28))) return;
  const uint64_t lr = ctx.lr;
  const uint32_t manager = REX_LOAD_U32(slot);
  Announce(ctx, base, manager);
  if (const uint32_t stack = REX_LOAD_U32(manager + 300)) {
    Settle(ctx, base, stack);
    uint32_t end = REX_LOAD_U32(stack + 4);
    if (end == REX_LOAD_U32(stack + 8)) {
      ctx.r3.u64 = stack;
      ctx.r4.u64 = 1;
      ctx.lr = 0x8246BD9Cu;
      sub_8246BB68(ctx, base);
      end = REX_LOAD_U32(stack + 4);
    }
    if (end) {
      REX_STORE_U32(end, slot);
      std::memcpy(REX_RAW_ADDR(end + 4), REX_RAW_ADDR(slot + 28), 20);
      Save(base, end + 24, v);
    }
    REX_STORE_U32(stack + 4, end + 44);
  }
  Save(base, slot + 28, v);
  Link(base, manager, slot);
  ctx.lr = lr;
}

inline void Undo(PPCContext& ctx, uint8_t* base, uint32_t stack) {
  const uint64_t lr = ctx.lr;
  Settle(ctx, base, stack);
  uint32_t left = Records(REX_LOAD_U32(stack + 4) - REX_LOAD_U32(stack)) - REX_LOAD_U32(stack + 16);
  for (bool first = true; left; --left, first = false) {
    const uint32_t record = REX_LOAD_U32(stack + 4) - 44;
    if (first) Announce(ctx, base, REX_LOAD_U32(REX_LOAD_U32(record)));
    const uint32_t slot = REX_LOAD_U32(record);
    Save(base, slot + 28, Load(base, record + 4));
    Link(base, REX_LOAD_U32(slot), slot);
    const uint32_t end = REX_LOAD_U32(stack + 4);
    if (end != REX_LOAD_U32(stack)) REX_STORE_U32(stack + 4, end - 44);
  }
  ctx.lr = lr;
}

inline uint32_t Flush(PPCContext& ctx, uint8_t* base, uint32_t manager) {
  const uint64_t lr = ctx.lr;
  uint32_t all = 1;
  for (;;) {
    const uint32_t slot = REX_LOAD_U32(manager + 28);
    if (slot == manager + 4) break;
    if (Same(Load(base, slot + 28), Load(base, slot + 88))) { Unlink(base, slot); continue; }
    if (const uint32_t target = REX_LOAD_U32(slot + 116)) {
      ctx.r3.u64 = slot;
      ctx.r4.u64 = slot + 88;
      ctx.lr = 0x8246B42Cu;
      REX_CALL_INDIRECT_FUNC(target);
      all &= ctx.r3.u32 & 0xFFu;
    } else {
      Unlink(base, slot);
    }
    Save(base, slot + 88, Load(base, slot + 28));
  }
  ctx.lr = lr;
  return all;
}

// --- check mode (main thread) ---
struct Checker { const char* what; uint64_t calls = 0, bad = 0; };
inline void Result(Checker& c, bool ok) {
  ++c.calls;
  if (!ok && ++c.bad <= 10) Bj3StateReport(c.what, c.calls, c.bad);
  if (c.calls % 200000 == 0) Bj3StateReport(c.what, c.calls, c.bad);
}
inline void CheckSet(PPCContext& ctx, uint8_t* base, uint32_t slot, const Value& v) {
  static Checker own{"set, recompiled"}, native{"set, native"};
  static bool turn = false;
  turn = !turn;
  const Value old = Load(base, slot + 28);
  const uint32_t manager = REX_LOAD_U32(slot), stack = REX_LOAD_U32(manager + 300), end = stack ? REX_LOAD_U32(stack + 4) : 0;
  const bool same = Same(v, old), listed = REX_LOAD_U32(slot + 20) != slot;
  if (turn) Set(ctx, base, slot, v); else __imp__sub_8246C978(ctx, base);
  const Value now = Load(base, slot + 28);
  bool ok;
  if (same) {
    ok = std::memcmp(&now, &old, 20) == 0 && (!stack || REX_LOAD_U32(stack + 4) == end);
  } else {
    ok = std::memcmp(&now, &v, 20) == 0 && REX_LOAD_U32(slot + 20) != slot;
    if (!listed) ok = ok && REX_LOAD_U32(manager + 28) == slot && REX_LOAD_U32(slot + 20) == manager + 4 && REX_LOAD_U32(REX_LOAD_U32(slot + 24) + 20) == slot;
    if (stack) {
      const uint32_t r = REX_LOAD_U32(stack + 4) - 44;
      const Value a = Load(base, r + 4), b = Load(base, r + 24);
      ok = ok && REX_LOAD_U32(r) == slot && std::memcmp(&a, &old, 20) == 0 && std::memcmp(&b, &v, 20) == 0;
    }
  }
  Result(turn ? native : own, ok);
}
inline void CheckUndo(PPCContext& ctx, uint8_t* base, uint32_t stack) {
  static Checker own{"undo, recompiled"}, native{"undo, native"};
  static bool turn = false;
  static uint8_t before[512 * 44];
  turn = !turn;
  const uint64_t lr = ctx.lr;
  Settle(ctx, base, stack);
  ctx.lr = lr;
  ctx.r3.u64 = stack;
  const uint32_t begin = REX_LOAD_U32(stack), count = Records(REX_LOAD_U32(stack + 4) - begin), mark = REX_LOAD_U32(stack + 16);
  const uint32_t n = count - mark, at = begin + 44 * mark;
  const bool fits = n <= 512;
  if (fits) std::memcpy(before, REX_RAW_ADDR(at), n * 44);
  if (turn) Undo(ctx, base, stack); else __imp__sub_8246CBD0(ctx, base);
  if (!fits) return;
  bool ok = REX_LOAD_U32(stack + 4) == REX_LOAD_U32(stack) + 44 * mark;
  for (uint32_t i = 0; i < n; ++i) {  // the oldest change of a slot decides its final value
    uint32_t slot;
    std::memcpy(&slot, before + 44 * i, 4);
    bool first = true;
    for (uint32_t k = 0; k < i && first; ++k) first = std::memcmp(before + 44 * k, &slot, 4) != 0;
    if (first) ok = ok && std::memcmp(REX_RAW_ADDR(__builtin_bswap32(slot) + 28), before + 44 * i + 4, 20) == 0;
  }
  Result(turn ? native : own, ok);
}
inline void CheckFlush(PPCContext& ctx, uint8_t* base, uint32_t manager) {
  static Checker own{"flush, recompiled"}, native{"flush, native"};
  static bool turn = false;
  turn = !turn;
  uint32_t slots[256], n = 0;
  for (uint32_t s = REX_LOAD_U32(manager + 28); s != manager + 4 && n < 256; s = REX_LOAD_U32(s + 24)) slots[n++] = s;
  if (turn) ctx.r3.u64 = Flush(ctx, base, manager); else __imp__sub_8246B3D0(ctx, base);
  bool ok = REX_LOAD_U32(manager + 28) == manager + 4 && REX_LOAD_U32(manager + 24) == manager + 4;
  // A send function may rewrite other slots that were already sent (a render target change sets the viewport), so a
  // difference counts as wrong only in the slot sent last; the others are counted apart, per side.
  static Checker own_later{"flush, recompiled: rewritten by a later send"}, native_later{"flush, native: rewritten by a later send"};
  for (uint32_t i = 0; i < n; ++i) {  // Same() is never true for types above 3 (sent every time): the same bits count too
    const Value now = Load(base, slots[i] + 28), sent = Load(base, slots[i] + 88);
    const bool equal = Same(now, sent) || std::memcmp(&now, &sent, 20) == 0;
    ok = ok && REX_LOAD_U32(slots[i] + 20) == slots[i] && (equal || i + 1 < n);
    if (i + 1 == n) continue;
    Checker& later = turn ? native_later : own_later;
    later.bad += !equal;
    if (++later.calls % 1000000 == 0) Bj3StateNote(later.what, later.calls, later.bad);
  }
  Result(turn ? native : own, ok);
}

// --- hooks ---
inline bool HookSet(PPCContext& ctx, uint8_t* base) {  // sub_8246C978
  if (!On()) return false;
  const uint32_t slot = ctx.r3.u32;
  const Value v = Load(base, ctx.r4.u32);
  if (CheckOn()) CheckSet(ctx, base, slot, v); else Set(ctx, base, slot, v);
  return true;
}
template <uint32_t Table>
inline bool HookConstants(PPCContext& ctx, uint8_t* base) {  // sub_825322A8 (+208), sub_82532230 (+192)
  if (!On() || CheckOn()) return false;
  const uint32_t device = ctx.r3.u32, first = ctx.r4.u32, from = ctx.r5.u32, count = ctx.r6.u32;
  for (uint32_t i = 0; i < count; ++i) {
    Value v;
    v.w[0] = __builtin_bswap32(3);
    std::memcpy(&v.w[1], REX_RAW_ADDR(from + 16 * i), 16);
    Set(ctx, base, REX_LOAD_U32(REX_LOAD_U32(device + 488) + Table) + 148 * (first + i), v);
  }
  return true;
}
inline bool HookUndo(PPCContext& ctx, uint8_t* base) {  // sub_8246CBD0
  if (!On()) return false;
  if (CheckOn()) CheckUndo(ctx, base, ctx.r3.u32); else Undo(ctx, base, ctx.r3.u32);
  return true;
}
inline bool HookPop(PPCContext& ctx, uint8_t* base) {  // sub_8246CD00
  if (!On()) return false;
  const uint32_t stack = ctx.r3.u32;
  if (CheckOn()) CheckUndo(ctx, base, stack); else Undo(ctx, base, stack);
  const uint32_t end = REX_LOAD_U32(stack + 24);
  REX_STORE_U32(stack + 16, REX_LOAD_U32(end - 4));
  if (REX_LOAD_U32(stack + 20) != end) REX_STORE_U32(stack + 24, end - 4);
  return true;
}
inline bool HookPush(PPCContext& ctx, uint8_t* base) {  // sub_8246CCB0
  if (!On()) return false;
  const uint64_t lr = ctx.lr;
  const uint32_t stack = ctx.r3.u32;
  Settle(ctx, base, stack);
  const uint32_t end = REX_LOAD_U32(stack + 24);
  if (end && end != REX_LOAD_U32(stack + 28)) {
    REX_STORE_U32(end, REX_LOAD_U32(stack + 16));
    REX_STORE_U32(stack + 24, end + 4);
  } else {
    ctx.r3.u64 = stack + 20;
    ctx.r4.u64 = stack + 16;
    ctx.lr = 0x8246CCD4u;
    sub_8246C4E0(ctx, base);
  }
  REX_STORE_U32(stack + 16, Records(REX_LOAD_U32(stack + 4) - REX_LOAD_U32(stack)));
  ctx.lr = lr;
  return true;
}
inline bool HookFlush(PPCContext& ctx, uint8_t* base) {  // sub_8246B3D0
  if (!On()) return false;
  if (CheckOn()) CheckFlush(ctx, base, ctx.r3.u32); else ctx.r3.u64 = Flush(ctx, base, ctx.r3.u32);
  return true;
}
}  // namespace bejeweled3::state
