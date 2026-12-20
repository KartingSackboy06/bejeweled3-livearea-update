// bejeweled3-vita (apply_vita_gstate.py, 2026-12-19): Graphics::PushState / PopState (sub_8240F188 / sub_8240F248).
// The game builds an empty state, copies it into a new list node, then copies the real state over it, with six calls; Diamond Mine does this for every
// ground cell (~23 % of its main thread). Here: one copy. Graphics g: +4 state (108 bytes; +48/+52/+56 its clip list), +112 device, +116 target,
// +136 list (end node, count, node pool). Node: next, previous, state. Pool: +0 memory, +4 size, +8 how many, +12 used, +16 flags.
// Off: ux0:data/bejeweled3/nogstate.txt.
// 2026-12-20, the batch goes on (off: nolazy.txt): the game sends its batch of finished triangles at every push and pop. A push changes no render state; a pop
// is followed by a send only when it really changes one. Not counted as a change: the texture of stage 0 and the two numbers of its place in the sheet. Every
// way to draw sets them itself (it has to: the drawing before it may have left any), and the places are in the corners already; so they stay as they are.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>

REX_EXTERN(sub_82316A10);         // operator new
REX_EXTERN(sub_8248F868);         // operator delete
REX_EXTERN(sub_825DD3B8);         // free
REX_EXTERN(sub_822CD7C0);         // clip list = clip list
REX_EXTERN(__imp__sub_8255F470);  // device: send the batch
REX_EXTERN(sub_8246CCB0);         // render states: remember
REX_EXTERN(sub_8246CD00);         // render states: put back

namespace bejeweled3::gstate {
constexpr uint32_t kNode = 116, kDeviceTable = 0x820711DCu;
inline bool On() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nogstate.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
inline bool Lazy() {
  static const bool on = [] { std::FILE* f = std::fopen("ux0:data/bejeweled3/nolazy.txt", "rb"); if (f) std::fclose(f); return f == nullptr; }();
  return on;
}
// Does the pop (sub_8246CD00) leave every state as it is? Its entries above the marker +16: state, five words of its value (state +28).
inline bool PopKeeps(uint8_t* base, uint32_t states) {
  const uint32_t mgr = REX_LOAD_U32(states + 300), d = REX_LOAD_U32(states + 488);
  if (!mgr || !d || REX_LOAD_U32(mgr + 40) != REX_LOAD_U32(mgr + 44)) return false;
  const uint32_t e = REX_LOAD_U32(mgr + 4);
  const int32_t count = int32_t(e - REX_LOAD_U32(mgr)) / 44, n = count - int32_t(REX_LOAD_U32(mgr + 16));
  if (n < 0 || n > count) return false;
  const uint32_t texture = REX_LOAD_U32(d + 176), size = REX_LOAD_U32(d + 224), place = REX_LOAD_U32(d + 240);
  for (int32_t k = 1; k <= n; ++k) {
    const uint32_t at = e - 44u * uint32_t(k), st = REX_LOAD_U32(at);
    if (st == texture || st == size || st == place) std::memcpy(REX_RAW_ADDR(at + 4), REX_RAW_ADDR(st + 28), 20);
    else if (std::memcmp(REX_RAW_ADDR(at + 4), REX_RAW_ADDR(st + 28), 20) != 0) return false;
  }
  return true;
}
inline void Device(PPCContext& ctx, uint8_t* base, uint32_t g, bool push) {
  const uint32_t dev = REX_LOAD_U32(g + 112), table = REX_LOAD_U32(dev);
  if (table != kDeviceTable || REX_LOAD_U32(g + 116) != REX_LOAD_U32(dev + 120)) {
    ctx.r3.u64 = dev, ctx.r4.u64 = g + 116;
    ctx.lr = 0x8240F1F4u;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(table + 16));
  }
  if (table != kDeviceTable) {
    ctx.r3.u64 = dev;
    ctx.lr = 0x8240F208u;
    REX_CALL_INDIRECT_FUNC(REX_LOAD_U32(table + (push ? 24 : 28)));
    return;
  }
  if (REX_LOAD_U8(dev + 64) && REX_LOAD_U32(dev + 88) && !(Lazy() && (push || PopKeeps(base, REX_LOAD_U32(dev + 116))))) {
    ctx.r3.u64 = dev;
    ctx.lr = 0x8255F8E8u;
    __imp__sub_8255F470(ctx, base);
  }
  ctx.r3.u64 = REX_LOAD_U32(REX_LOAD_U32(dev + 116) + 300);
  ctx.lr = 0x8255F8F4u;
  if (push) sub_8246CCB0(ctx, base); else sub_8246CD00(ctx, base);
}
inline bool Pooled(uint8_t* base, uint32_t pool) { return pool && REX_LOAD_U32(pool + 4) >= kNode; }

inline bool Push(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint64_t lr = ctx.lr;
  const uint32_t g = ctx.r3.u32, end = REX_LOAD_U32(g + 136), pool = REX_LOAD_U32(g + 144);
  uint32_t node = 0;
  if (Pooled(base, pool)) {
    const uint32_t memory = REX_LOAD_U32(pool), n = REX_LOAD_U32(pool + 8), flags = REX_LOAD_U32(pool + 16);
    if (!memory) return false;  // the game sets the pool up
    for (uint32_t i = 0; i < n; ++i)
      if (!REX_LOAD_U8(flags + i)) {
        REX_STORE_U8(flags + i, 1);
        REX_STORE_U32(pool + 12, REX_LOAD_U32(pool + 12) + 1);
        node = memory + i * REX_LOAD_U32(pool + 4);
        break;
      }
    if (!node) return false;
  } else {
    ctx.r3.u64 = kNode;
    ctx.lr = 0x8240EF70u;
    sub_82316A10(ctx, base);
    node = ctx.r3.u32;
  }
  std::memcpy(REX_RAW_ADDR(node + 8), REX_RAW_ADDR(g + 4), 108);
  REX_STORE_U32(node + 52, 0), REX_STORE_U32(node + 56, 0), REX_STORE_U32(node + 60, 0);
  if (REX_LOAD_U32(g + 48) != REX_LOAD_U32(g + 52)) {
    ctx.r3.u64 = node + 52, ctx.r4.u64 = g + 48;
    ctx.lr = 0x8240E368u;
    sub_822CD7C0(ctx, base);
  }
  const uint32_t last = REX_LOAD_U32(end + 4);
  REX_STORE_U32(node, end), REX_STORE_U32(node + 4, last);
  REX_STORE_U32(end + 4, node), REX_STORE_U32(last, node);
  REX_STORE_U32(g + 140, REX_LOAD_U32(g + 140) + 1);
  Device(ctx, base, g, true);
  ctx.lr = lr;
  return true;
}

inline bool Pop(PPCContext& ctx, uint8_t* base) {
  if (!On()) return false;
  const uint64_t lr = ctx.lr;
  const uint32_t g = ctx.r3.u32;
  if (const uint32_t count = REX_LOAD_U32(g + 140)) {
    const uint32_t end = REX_LOAD_U32(g + 136), node = REX_LOAD_U32(end + 4), pool = REX_LOAD_U32(g + 144);
    if (node == end) return false;
    std::memcpy(REX_RAW_ADDR(g + 4), REX_RAW_ADDR(node + 8), 44);
    std::memcpy(REX_RAW_ADDR(g + 64), REX_RAW_ADDR(node + 68), 45);
    if (REX_LOAD_U32(node + 52) == REX_LOAD_U32(node + 56)) {
      REX_STORE_U32(g + 52, REX_LOAD_U32(g + 48));
    } else {
      ctx.r3.u64 = g + 48, ctx.r4.u64 = node + 52;
      ctx.lr = 0x8240E368u;
      sub_822CD7C0(ctx, base);
    }
    const uint32_t next = REX_LOAD_U32(node), last = REX_LOAD_U32(node + 4);
    REX_STORE_U32(last, next), REX_STORE_U32(next + 4, last);
    if (const uint32_t clips = REX_LOAD_U32(node + 52)) {
      ctx.r3.u64 = clips;
      ctx.lr = 0x822C9174u;
      sub_825DD3B8(ctx, base);
    }
    if (Pooled(base, pool)) {
      REX_STORE_U8(REX_LOAD_U32(pool + 16) + (node - REX_LOAD_U32(pool)) / REX_LOAD_U32(pool + 4), 0);
      REX_STORE_U32(pool + 12, REX_LOAD_U32(pool + 12) - 1);
    } else {
      ctx.r3.u64 = node;
      ctx.lr = 0x8240F06Cu;
      sub_8248F868(ctx, base);
    }
    REX_STORE_U32(g + 140, count - 1);
  }
  Device(ctx, base, g, false);
  ctx.lr = lr;
  return true;
}
}  // namespace bejeweled3::gstate
