// bejeweled3-vita (apply_vita_gemlist_native.py, 2026-12-18): the level entry's 3D gems as one list.
//   sub_829BB4E8  (transition r3, graphics r4): every visible gem: effects behind it (sub_829B8160, 0), the gem
//                 (sub_829BA9C8), effects in front of it (sub_829B8160, 1)
// The game opens the effect, starts two passes, sets every state, draws and undoes all of it again for each gem. Here the
// effect stays open over a run of gems; per draw only what differs from the draw before goes to the device: shaders, two
// render states, at most 15 shader constants, the mesh. A gem with something to draw around it ends the run.
// Same draws in the same order with the same states. The matrix slots of the fixed pipeline stay as they are: with shaders set
// their send function does nothing.
// Off: ux0:data/bejeweled3/nogemlist.txt (or nohyp.txt). Check: gemlistcheck.txt draws a list with the game's code, then again
// here, and compares the states sent, the shader constants and the arguments at every draw, and the states left behind.
#pragma once
#include <vector>
#include "bj3_hyper_native.h"
#include "bj3_state_native.h"

REX_EXTERN(__imp__sub_829BB4E8);
REX_EXTERN(sub_829B8160);
REX_EXTERN(sub_829BA9C8);
REX_EXTERN(sub_8244D5E8);
REX_EXTERN(sub_82532930);
REX_EXTERN(sub_825326D8);
REX_EXTERN(sub_82532698);
REX_EXTERN(sub_82560080);
REX_EXTERN(sub_8255E2F8);
REX_EXTERN(sub_82532998);
REX_EXTERN(sub_82531F28);
void Bj3GemListReport(uint64_t lists, uint64_t draws, uint64_t bad, const char* what, uint32_t draw, uint32_t where, uint32_t want,
                      uint32_t got);

namespace bejeweled3::gemlist {
using effect::Be;
using effect::RF;
using hyper::Call;
using state::Value;

inline bool On() {
  static const bool on = !effect::Exists("ux0:data/bejeweled3/nogemlist.txt") && hyper::On();
  return on;
}
inline bool CheckOn() {
  static const bool on = effect::Exists("ux0:data/bejeweled3/gemlistcheck.txt");
  return on;
}

enum : uint8_t { kWorld = 10, kWorldViewProj = 11, kGuest = 12 };  // below 10: the gem's value with that number
struct Param { uint8_t kind, vertex, count; uint16_t reg; uint32_t from; };
struct Pass { uint32_t vs, ps, n; Param p[16]; };
struct Mesh { uint32_t part, tex; };

inline uint32_t s_used[2];  // constants (vertex, pixel) the shaders of the current draw read; for the check
inline uint32_t s_draws = 0, s_from = 0;
constexpr uint32_t kCaptured = 16;

struct Session {
  bool open = false;
  uint32_t self, graphics, F, g3, fx, device, manager, regs;  // regs: the D3D device
  uint32_t vs_slots, ps_slots, vs_slot, ps_slot, tex_slot, state_slot[2], state_value[2][2];
  uint32_t vec[10];
  Pass pass[2];
  Mesh mesh[16];
  hyper::Gem gem;
  float vp[16];
  uint32_t kept_vs, kept_ps, kept;  // slots whose old value is already in the undo list
  uint32_t part;                    // the mesh part set now
};

inline uint32_t Table(uint8_t* base, uint32_t manager, uint32_t at) { return REX_LOAD_U32(REX_LOAD_U32(manager + 488) + at); }

// A state inside the run. The first change goes through the manager (undo list); later ones only need the new value.
inline void Put(PPCContext& ctx, uint8_t* base, Session& s, uint32_t bit, uint32_t slot, uint32_t type, uint32_t value) {
  if (REX_LOAD_U32(slot + 32) == value && REX_LOAD_U32(slot + 28) == type) return;
  if (!(s.kept >> bit & 1)) {
    Value v = state::Load(base, slot + 28);
    v.w[0] = __builtin_bswap32(type);
    v.w[1] = __builtin_bswap32(value);
    state::Set(ctx, base, slot, v);
    s.kept |= 1u << bit;
    return;
  }
  REX_STORE_U32(slot + 28, type);
  REX_STORE_U32(slot + 32, value);
  state::Link(base, REX_LOAD_U32(slot), slot);
}

// A shader constant: as above; a slot that is not waiting to be sent goes straight to the device (its send function copies
// the four floats and sets the dirty bit).
inline void PutConstant(PPCContext& ctx, uint8_t* base, Session& s, bool vertex, uint32_t reg, const uint32_t* be) {
  const uint32_t slot = (vertex ? s.vs_slots : s.ps_slots) + 148 * reg;
  uint8_t* now = reinterpret_cast<uint8_t*>(REX_RAW_ADDR(slot + 28));
  if (std::memcmp(now + 4, be, 16) == 0 && REX_LOAD_U32(slot + 28) == 3) return;
  Value v;
  v.w[0] = __builtin_bswap32(3);
  std::memcpy(&v.w[1], be, 16);
  uint32_t& kept = vertex ? s.kept_vs : s.kept_ps;
  if (!(kept >> reg & 1)) {
    state::Set(ctx, base, slot, v);
    if (std::memcmp(now + 4, be, 16) == 0) kept |= 1u << reg;  // not when it counted as equal (0 and -0)
    return;
  }
  std::memcpy(now, &v, 20);
  if (REX_LOAD_U32(slot + 20) != slot) return;  // waiting already
  std::memcpy(now + 60, &v, 20);
  const uint32_t n = REX_LOAD_U32(slot + 12);
  std::memcpy(REX_RAW_ADDR(s.regs + (vertex ? 1920 : 6016) + 16 * n), be, 16);
  uint64_t dirty;
  uint8_t* d = reinterpret_cast<uint8_t*>(REX_RAW_ADDR(s.regs + (vertex ? 0 : 8)));
  std::memcpy(&dirty, d, 8);
  dirty |= __builtin_bswap64((1ull << 63) >> (n >> 2));
  std::memcpy(d, &dirty, 8);
}

// What the two passes need; false = something this code does not know, the gems go one by one.
inline bool ReadPasses(uint8_t* base, Session& s) {
  const uint32_t technique = REX_LOAD_U32(s.fx + 60);
  if (!technique) return false;
  const uint32_t list = REX_LOAD_U32(technique + 16), map = REX_LOAD_U32(technique + 12);
  if (REX_LOAD_U32(technique + 20) - list != 8 || map != s.fx + 12) return false;
  for (uint32_t i = 0; i < 2; ++i) {
    const uint32_t q = REX_LOAD_U32(list + 4 * i), def = REX_LOAD_U32(q + 8);
    Pass& p = s.pass[i];
    p.vs = REX_LOAD_U32(q + 12);
    p.ps = REX_LOAD_U32(q + 16);
    p.n = 0;
    if (!p.vs || !p.ps || REX_LOAD_U32(q + 4) != s.device || REX_LOAD_U32(def + 44) != REX_LOAD_U32(def + 48)) return false;
    for (uint32_t k = 0; k < 2; ++k) {
      for (uint32_t e = REX_LOAD_U32(def + 76 + 32 * k), end = REX_LOAD_U32(def + 80 + 32 * k); e < end; e += 72) {
        if (REX_LOAD_U32(e) != 0) continue;  // a texture
        Param a{};
        a.vertex = k == 0;
        a.reg = uint16_t(REX_LOAD_U32(e + 64));
        uint32_t count = REX_LOAD_U32(e + 68);
        const uint32_t v = effect::Find(base, map, e + 4), semantic = REX_LOAD_U32(e + 60);
        if (v) {
          a.kind = kGuest;
          for (uint8_t j = 0; j < 10; ++j) if (s.vec[j] == v) a.kind = j;
          a.from = REX_LOAD_U32(v);
          const uint32_t have = (REX_LOAD_U32(v + 4) - a.from) / 16;
          if (a.kind < 10 && count > 1) return false;
          if (have < count) count = have;
        } else if (semantic == 9 || semantic == 15) {
          a.kind = semantic == 9 ? kWorld : kWorldViewProj;
          if (count > 4) count = 4;
        } else if (semantic == 0) {
          continue;
        } else {
          return false;
        }
        if (!count) continue;
        a.count = uint8_t(count);
        if (a.reg + count > 32 || p.n == 16) return false;
        p.p[p.n++] = a;
      }
    }
  }
  return true;
}

inline void Close(PPCContext& ctx, uint8_t* base, Session& s) {
  if (!s.open) return;
  s.open = false;
  s_used[0] = s_used[1] = 0;
  for (int i = 0; i < 10; ++i) effect::Store(base, s.vec[i], s.gem.v[i].be, s.gem.v[i].count);  // as the last gem leaves them
  Call(ctx, base, sub_8256BC48, s.fx, s.F + 84, 0);
  Call(ctx, base, sub_8256BB30, s.fx, s.F + 84);
  Call(ctx, base, sub_8240F248, s.graphics);
}

inline bool Open(PPCContext& ctx, uint8_t* base, Session& s, uint32_t gem, uint32_t type) {
  const uint32_t F = s.F;
  Call(ctx, base, sub_8231A498, s.graphics);
  s.g3 = ctx.r3.u32;
  if (!s.g3) return false;
  Call(ctx, base, sub_8240A6A0, s.g3, REX_LOAD_U32(0x82FADABCu));
  s.fx = ctx.r3.u32;
  if (!s.fx) return false;
  hyper::Compute(ctx, base, s.self, gem, type, s.gem);
  if (!hyper::Ready(base, s.fx, s.gem, s.vec)) return false;
  s.device = REX_LOAD_U32(s.g3 + 4);
  s.manager = REX_LOAD_U32(s.device + 116);
  s.regs = REX_LOAD_U32(s.manager + 504);

  Call(ctx, base, sub_8240F188, s.graphics);
  Call(ctx, base, sub_822DD8D8, s.self + 8196, F + 688);
  {
    ctx.r3.u64 = s.self + 8196;
    ctx.r4.u64 = F + 752;
    ctx.lr = 0x829BAA2Cu;
    const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(s.self + 8196));
    REX_CALL_INDIRECT_FUNC(target);
  }
  for (uint32_t r = 0; r < 4; ++r)
    for (uint32_t c = 0; c < 4; ++c) {
      float v = 0.0f;
      for (uint32_t k = 0; k < 4; ++k) v += RF(base, F + 688 + 16 * r + 4 * k) * RF(base, F + 752 + 16 * k + 4 * c);
      s.vp[4 * r + c] = v;
    }
  std::memcpy(REX_RAW_ADDR(F + 368), "Gem3D\0\0", 8);
  REX_STORE_U32(F + 384, 5);
  REX_STORE_U32(F + 388, 15);
  Call(ctx, base, sub_8256B798, s.fx, F + 368, 1);
  REX_STORE_U32(F + 88, REX_LOAD_U32(s.graphics + 116));
  Call(ctx, base, sub_8256BB88, s.fx, F + 84, F + 88);
  Call(ctx, base, sub_8240A648, s.g3, 0, 1);
  Call(ctx, base, sub_8240A350, s.g3, 5, 6);
  Call(ctx, base, sub_8240A468, s.g3, F + 688);
  Call(ctx, base, sub_8240A4D0, s.g3, F + 752);
  if (!ReadPasses(base, s)) {
    Call(ctx, base, sub_8256BB30, s.fx, F + 84);
    Call(ctx, base, sub_8240F248, s.graphics);
    return false;
  }
  for (int i = 0; i < 10; ++i) effect::Store(base, s.vec[i], s.gem.v[i].be, s.gem.v[i].count);
  Call(ctx, base, sub_8256C1A8, s.fx, F + 84, 0);
  s.open = true;

  // The two render states that differ between the passes: write to depth (game's 14) and culling (22). Their numbers in the
  // manager come from the game's table, their values from its own setters.
  for (uint32_t i = 0; i < 2; ++i) {
    Call(ctx, base, sub_8255E2F8, i ? 22 : 14);
    s.state_slot[i] = REX_LOAD_U32(s.manager + 360) + 148 * ctx.r3.u32;
  }
  for (uint32_t p = 0; p < 2; ++p) {
    Call(ctx, base, sub_8240A2F8, s.g3, 2, p);
    Call(ctx, base, sub_8240A3A8, s.g3, p, 1 - p);
    for (uint32_t i = 0; i < 2; ++i) s.state_value[p][i] = REX_LOAD_U32(s.state_slot[i] + 32);
  }
  Call(ctx, base, sub_82532998, s.manager, 1);
  Call(ctx, base, sub_82531F28, s.manager, 304, 1);
  Call(ctx, base, sub_82560080, s.device, 0);

  s.vs_slots = Table(base, s.manager, 208);
  s.ps_slots = Table(base, s.manager, 192);
  s.vs_slot = Table(base, s.manager, 64);
  s.ps_slot = Table(base, s.manager, 48);
  s.tex_slot = Table(base, s.manager, 176);
  s.kept_vs = s.kept_ps = s.kept = 0;
  s.part = 0;
  std::memset(s.mesh, 0, sizeof s.mesh);
  // the passes' states belong to one context (the mesh draw would switch to its own)
  if (REX_LOAD_U32(s.g3 + 8) != REX_LOAD_U32(s.device + 120)) {
    Close(ctx, base, s);
    return false;
  }
  return true;
}

// The gem's mesh: one part, already in its buffers, no second texture, empty callbacks. 0 = draw this gem the old way.
inline uint32_t Part(uint8_t* base, uint32_t type) {
  const uint32_t mesh = REX_LOAD_U32(REX_LOAD_U32(0x82FB23DCu) + 4 * (type + 664));
  if (!mesh) return 0;
  if (const uint32_t listener = REX_LOAD_U32(mesh + 32))
    if (REX_LOAD_U32(listener) != 0x82279B18u) return 0;
  const uint32_t head = REX_LOAD_U32(mesh + 40), node = REX_LOAD_U32(head);
  if (node == head || REX_LOAD_U32(node) != head) return 0;
  const uint32_t part = REX_LOAD_U32(node + 8);
  if (REX_LOAD_U32(part + 100) || REX_LOAD_U32(part + 104) || !REX_LOAD_U32(part + 108) || !REX_LOAD_U32(part + 112)) return 0;
  if (REX_LOAD_U32(part + 72) || REX_LOAD_U32(part + 76)) return 0;
  return part;
}

// The three slots of the vertex stream (buffer, offset, stride) share one send function, sub_82531A98: it sends them all and
// takes all three off the list, but the manager then notes only the slot it was called for as sent. A stale note would keep
// a later gem with that buffer from being sent (the game has this too, hidden by undoing everything after each draw).
inline void StreamSent(uint8_t* base, const Session& s) {
  const uint32_t streams = REX_LOAD_U32(s.manager + 440);
  for (uint32_t i = 0; i < 3; ++i) {
    const uint32_t slot = REX_LOAD_U32(streams + 16 * i);
    if (REX_LOAD_U32(slot + 20) == slot) state::Save(base, slot + 88, state::Load(base, slot + 28));
  }
}

inline void SetMesh(PPCContext& ctx, uint8_t* base, Session& s, uint32_t part, uint32_t type) {
  if (s.part == part) return;
  Mesh& m = s.mesh[type];
  if (m.part == part && REX_LOAD_U32(part + 84) == REX_LOAD_U32(s.part + 84) && REX_LOAD_U32(part + 88) == REX_LOAD_U32(s.part + 88)) {
    const uint32_t stream = REX_LOAD_U32(REX_LOAD_U32(s.manager + 440));
    Put(ctx, base, s, 0, s.tex_slot, 2, m.tex);
    Put(ctx, base, s, 1, stream, 2, REX_LOAD_U32(part + 108));
    Put(ctx, base, s, 2, Table(base, s.manager, 32), 2, REX_LOAD_U32(part + 112));
  } else {  // its first draw of the run: the game's setters, which also fetch the texture
    Call(ctx, base, sub_8244D5E8, part + 60);
    const uint32_t texture = ctx.r3.u32;
    ctx.r3.u64 = s.device; ctx.r4.u64 = 0; ctx.r5.u64 = texture;
    ctx.lr = 0x825611ACu;
    const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(s.device) + 256);
    REX_CALL_INDIRECT_FUNC(target);
    Call(ctx, base, sub_82532930, s.manager, REX_LOAD_U32(part + 84));
    Call(ctx, base, sub_825326D8, s.manager, 0, REX_LOAD_U32(part + 108), 0, REX_LOAD_U32(part + 88));
    Call(ctx, base, sub_82532698, s.manager, REX_LOAD_U32(part + 112));
    m.part = part;
    m.tex = REX_LOAD_U32(s.tex_slot + 32);
  }
  s.part = part;
}

// sub_82539148 on the gem's transform: position, three turned axes, scale.
inline void World(const float* t, float* m) {
  for (uint32_t r = 0; r < 3; ++r) {
    for (uint32_t c = 0; c < 3; ++c) m[4 * r + c] = t[3 + 3 * r + c] * t[12 + r];
    m[4 * r + 3] = 0.0f;
    m[12 + r] = t[r];
  }
  m[15] = 1.0f;
}

inline void DrawGem(PPCContext& ctx, uint8_t* base, Session& s, uint32_t gem, uint32_t type, uint32_t part) {
  SetMesh(ctx, base, s, part, type);
  for (uint32_t p = 0; p < 2; ++p) {
    const Pass& pass = s.pass[p];
    float t[15], world[16], wvp[16];
    for (uint32_t i = 0; i < 15; ++i) t[i] = RF(base, gem + 12 + 4 * i);
    if (p == 0) for (uint32_t i = 12; i < 15; ++i) t[i] = [&] { const uint32_t w = __builtin_bswap32(s.gem.enlarged[i]); float f; std::memcpy(&f, &w, 4); return f; }();
    World(t, world);
    for (uint32_t r = 0; r < 4; ++r)
      for (uint32_t c = 0; c < 4; ++c)
        wvp[4 * r + c] = world[4 * r] * s.vp[c] + world[4 * r + 1] * s.vp[4 + c] + world[4 * r + 2] * s.vp[8 + c] + world[4 * r + 3] * s.vp[12 + c];
    uint32_t world_be[16], wvp_be[16];
    for (uint32_t i = 0; i < 16; ++i) { world_be[i] = Be(world[i]); wvp_be[i] = Be(wvp[i]); }
    s.gem.v[9].be[0] = Be(p ? s.gem.fade : s.gem.fade_first);

    Put(ctx, base, s, 3, s.vs_slot, 2, pass.vs);
    Put(ctx, base, s, 4, s.ps_slot, 2, pass.ps);
    for (uint32_t i = 0; i < 2; ++i) Put(ctx, base, s, 5 + i, s.state_slot[i], 0, s.state_value[p][i]);
    s_used[0] = s_used[1] = 0;
    for (uint32_t i = 0; i < pass.n; ++i) {
      const Param& a = pass.p[i];
      uint32_t be[4];
      const uint32_t* from = a.kind == kWorld ? world_be : a.kind == kWorldViewProj ? wvp_be : be;
      if (a.kind < 10) {
        const uint32_t n = s.gem.v[a.kind].count;
        for (uint32_t k = 0; k < 4; ++k) be[k] = k < n ? s.gem.v[a.kind].be[k] : 0;  // filled up with 0.0, as in effect::Store
      }
      for (uint32_t k = 0; k < a.count; ++k) {
        if (a.kind == kGuest) std::memcpy(be, REX_RAW_ADDR(a.from + 16 * k), 16);
        PutConstant(ctx, base, s, a.vertex, a.reg + k, a.kind == kGuest ? be : from + 4 * k);
        s_used[a.vertex ? 0 : 1] |= 1u << (a.reg + k);
      }
    }
    state::Flush(ctx, base, s.manager);
    if (p == 0) StreamSent(base, s);
    ctx.r3.u64 = s.device; ctx.r4.u64 = 4; ctx.r5.u64 = 0; ctx.r6.u64 = REX_LOAD_U32(part + 92); ctx.r7.u64 = 0;
    ctx.r8.u64 = uint32_t(int32_t(REX_LOAD_U32(part + 96)) / 3);
    ctx.lr = 0x825612A4u;
    const uint32_t target = REX_LOAD_U32(REX_LOAD_U32(s.device) + 372);
    REX_CALL_INDIRECT_FUNC(target);
  }
}

// Does sub_829B8160 draw anything for this gem?
inline bool Quiet(uint8_t* base, uint32_t self, uint32_t gem, uint32_t piece, int32_t type, bool after) {
  if (!(RF(base, gem + 92) < 1.0f)) return true;
  if (type == -1 && after) return false;
  const uint32_t board = REX_LOAD_U32(self + 8172), kind = REX_LOAD_U32(board + (after ? 4720 : 4716));
  for (uint32_t e = REX_LOAD_U32(piece + 1660), end = REX_LOAD_U32(piece + 1664); e < end; e += 4)
    if (REX_LOAD_U32(REX_LOAD_U32(e) + 456) == kind) return false;
  return true;
}

inline void Run(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t graphics) {
  const uint64_t lr = ctx.lr;
  const uint32_t sp = ctx.r1.u32;
  static Session s;  // main thread only; the list does not call itself
  s.open = false;
  s.self = self;
  s.graphics = graphics;
  s.F = sp - 1056;
  REX_STORE_U32(s.F, sp);
  ctx.r1.u32 = s.F;
  bool usable = true;
  for (uint32_t at = REX_LOAD_U32(self + 8180); at != REX_LOAD_U32(self + 8184); at += 4) {
    const uint32_t gem = REX_LOAD_U32(at);
    if (!REX_LOAD_U8(gem + 120)) continue;
    const uint32_t piece = REX_LOAD_U32(gem + 100);
    const int32_t type = int32_t(REX_LOAD_U32(piece + 576));
    auto around = [&](uint32_t after) {
      if (Quiet(base, self, gem, piece, type, after != 0)) return;
      Close(ctx, base, s);
      Call(ctx, base, sub_829B8160, self, graphics, gem, after);
    };
    around(0);
    if (type >= 0) {
      const uint32_t part = usable && type < 16 ? Part(base, uint32_t(type)) : 0;
      bool ready = part != 0;
      if (ready && s.open) hyper::Compute(ctx, base, self, gem, uint32_t(type), s.gem);
      if (ready && !s.open) ready = usable = Open(ctx, base, s, gem, uint32_t(type));
      if (ready) {
        DrawGem(ctx, base, s, gem, uint32_t(type), part);
      } else {
        Close(ctx, base, s);
        Call(ctx, base, sub_829BA9C8, self, graphics, gem);
      }
    }
    around(1);
  }
  Close(ctx, base, s);
  ctx.r1.u32 = sp;
  ctx.lr = lr;
}

// --- check mode ---
struct Entry { uint32_t table, index; uint32_t w[5]; };
template <class F>
inline void EachSlot(uint8_t* base, uint32_t manager, F&& f) {  // every slot but the fixed pipeline's matrices
  auto slots = [&](uint32_t table, uint32_t vec) {
    const uint32_t begin = REX_LOAD_U32(vec), end = REX_LOAD_U32(vec + 4);
    for (uint32_t s = begin, i = 0; s < end; s += 148, ++i) f(table, i, s);
  };
  slots(360, manager + 360);
  for (uint32_t T : {392u, 440u, 488u}) {
    const uint32_t begin = REX_LOAD_U32(manager + T), end = REX_LOAD_U32(manager + T + 4);
    for (uint32_t v = begin; v < end; v += 16) slots(T * 1000 + (v - begin), v);
  }
}
struct Shot { uint32_t args[6], used[2], stream[2]; std::vector<Entry> slots; uint8_t constants[2][512]; };
inline std::vector<Shot>* s_shots = nullptr;
inline bool s_second = false;  // the check's second drawing

inline void Snapshot(uint8_t* base, uint32_t manager, uint32_t offset, std::vector<Entry>& out) {
  EachSlot(base, manager, [&](uint32_t table, uint32_t index, uint32_t slot) {
    Entry e{table, index, {}};
    std::memcpy(e.w, REX_RAW_ADDR(slot + offset), 20);
    out.push_back(e);
  });
}
inline bool OnDraw(PPCContext& ctx, uint8_t* base) {  // sub_8255F3D0; true = do not draw
  if (!s_shots) return false;
  // Drawn twice, every gem would turn black: the black shell covers the gem, whose second copy fails the depth test.
  const bool skip = s_second;
  const uint32_t n = s_draws++;
  if (n < s_from || n >= s_from + kCaptured) return skip;
  s_shots->emplace_back();
  Shot& s = s_shots->back();
  const uint32_t args[6] = {ctx.r3.u32, ctx.r4.u32, ctx.r5.u32, ctx.r6.u32, ctx.r7.u32, ctx.r8.u32};
  std::memcpy(s.args, args, sizeof args);
  s.used[0] = s_used[0];
  s.used[1] = s_used[1];
  const uint32_t manager = REX_LOAD_U32(ctx.r3.u32 + 116), regs = REX_LOAD_U32(manager + 504);
  Snapshot(base, manager, 88, s.slots);
  s.stream[0] = REX_LOAD_U32(regs + 12812);  // the device's own vertex buffer and stride
  s.stream[1] = REX_LOAD_U8(regs + 12880);
  std::memcpy(s.constants[0], REX_RAW_ADDR(regs + 1920), 512);
  std::memcpy(s.constants[1], REX_RAW_ADDR(regs + 6016), 512);
  return skip;
}

inline uint64_t s_lists = 0, s_checked = 0, s_bad = 0, s_native = 0;  // s_native: compared draws that came from DrawGem
inline void Bad(const char* what, uint32_t draw, uint32_t where, uint32_t want, uint32_t got) {
  if (++s_bad <= 40) Bj3GemListReport(s_lists, s_checked, s_bad, what, draw, where, want, got);
}
inline bool Near(const uint32_t* a, const uint32_t* b, uint32_t n) {  // guest floats
  for (uint32_t i = 0; i < n; ++i) {
    if (a[i] == b[i]) continue;
    const uint32_t x = __builtin_bswap32(a[i]), y = __builtin_bswap32(b[i]);
    float f, g;
    std::memcpy(&f, &x, 4);
    std::memcpy(&g, &y, 4);
    float most = 1.0f;
    for (uint32_t k = 0; k < n; ++k) {
      const uint32_t z = __builtin_bswap32(a[k]);
      float h;
      std::memcpy(&h, &z, 4);
      most = std::fmax(most, std::fabs(h));
    }
    if (!(std::fabs(f - g) <= 1e-5f * most)) return false;
  }
  return true;
}
inline void Compare(const std::vector<Entry>& want, const std::vector<Entry>& got, const char* what, uint32_t draw, const uint32_t* used, bool sent) {
  if (want.size() != got.size()) return Bad("number of states", draw, 0, uint32_t(want.size()), uint32_t(got.size()));
  for (size_t i = 0; i < want.size(); ++i) {
    const Entry &a = want[i], &b = got[i];
    if (std::memcmp(a.w, b.w, 20) == 0) continue;
    if (a.table / 1000 == 440 && sent) continue;  // the note may be stale (StreamSent); the device's own stream is compared
    const bool vertex = a.table == 488208, pixel = a.table == 488192;
    if (used && (vertex || pixel)) {
      if (a.index >= 32 || !(used[vertex ? 0 : 1] >> a.index & 1)) continue;
      if (a.w[0] == b.w[0] && Near(a.w + 1, b.w + 1, 4)) continue;
    }
    const uint32_t type = __builtin_bswap32(a.w[0]);
    if (a.w[0] == b.w[0] && type < 3 && a.w[1] == b.w[1]) continue;  // the other words of a one-word value mean nothing
    uint32_t k = 0;
    while (a.w[k] == b.w[k]) ++k;
    Bad(what, draw, a.table * 1000 + a.index, __builtin_bswap32(a.w[k]), __builtin_bswap32(b.w[k]));
  }
}
inline void Check(PPCContext& ctx, uint8_t* base, uint32_t self, uint32_t graphics) {
  static std::vector<Shot> want, got;
  static std::vector<Entry> left_want, left_got;
  static uint32_t draws = 0, window = 0;
  Call(ctx, base, sub_8231A498, graphics);
  const uint32_t g3 = ctx.r3.u32, manager = g3 ? REX_LOAD_U32(REX_LOAD_U32(g3 + 4) + 116) : 0;
  want.clear(); got.clear(); left_want.clear(); left_got.clear();
  s_from = draws > kCaptured ? (window += kCaptured) % draws : 0;  // another part of the list every time
  s_draws = 0;
  s_shots = &want;
  Call(ctx, base, __imp__sub_829BB4E8, self, graphics);
  draws = s_draws;
  if (manager) Snapshot(base, manager, 28, left_want);
  s_draws = 0;
  s_shots = &got;
  s_second = true;
  Run(ctx, base, self, graphics);
  s_second = false;
  s_shots = nullptr;
  if (manager) Snapshot(base, manager, 28, left_got);
  ++s_lists;
  if (draws != s_draws) Bad("number of draws", 0, 0, draws, s_draws);
  for (size_t i = 0; i < want.size() && i < got.size(); ++i) {
    const Shot &a = want[i], &b = got[i];
    const uint32_t draw = s_from + uint32_t(i);
    ++s_checked;
    for (uint32_t k = 0; k < 6; ++k) if (a.args[k] != b.args[k]) Bad("draw argument", draw, k, a.args[k], b.args[k]);
    for (uint32_t k = 0; k < 2; ++k) if (a.stream[k] != b.stream[k]) Bad("vertex stream", draw, k, a.stream[k], b.stream[k]);
    const bool native = b.used[0] != 0;
    s_native += native;
    Compare(a.slots, b.slots, "state sent", draw, native ? b.used : nullptr, true);
    for (uint32_t t = 0; t < 2; ++t)
      for (uint32_t r = 0; r < 32; ++r) {
        if (native && !(b.used[t] >> r & 1)) continue;
        uint32_t x[4], y[4];
        std::memcpy(x, a.constants[t] + 16 * r, 16);
        std::memcpy(y, b.constants[t] + 16 * r, 16);
        if (!Near(x, y, 4)) Bad(t ? "pixel constant" : "vertex constant", draw, r, __builtin_bswap32(x[0]), __builtin_bswap32(y[0]));
      }
  }
  Compare(left_want, left_got, "state left behind", 0, nullptr, false);
  if (s_lists % 50 == 0) Bj3GemListReport(s_lists, s_checked, s_bad, nullptr, uint32_t(s_native), 0, 0, 0);
}

inline bool HookList(PPCContext& ctx, uint8_t* base) {
  if (!On() || s_shots) return false;
  const uint32_t self = ctx.r3.u32, graphics = ctx.r4.u32;
  const uint64_t lr = ctx.lr;
  if (CheckOn() && s_lists < 2000) Check(ctx, base, self, graphics); else Run(ctx, base, self, graphics);
  ctx.lr = lr;
  return true;
}
}  // namespace bejeweled3::gemlist
