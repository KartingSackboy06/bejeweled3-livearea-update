// PopAnim frame sharing (Vita memory, port/OPTIMIZATIONS.md "Why the game heap is 135 MB").
//
// The PopAnim loader (LoadSpriteDef, sub_82433808: this r3, buffer r4, sprite def r5) gives every frame of an
// animation its own copy of the state of every object on screen: the sprite def holds its frames vector at +4
// (begin +4, end +8), a frame is 36 bytes with its std::vector of 100-byte object states at +0 (begin +0, end +4,
// capacity end +8, allocator +12). In the frame loop (frame k: read the changes into a std::map of live objects,
// then resize the frame's vector, sub_82429B08, its only caller, and copy the map into it) frame k-1 is complete
// when frame k is resized. Most frames are byte for byte the previous one (a 60 s loop at 30 fps of a menu that
// hardly moves): 126.5 MB of these arrays at the board, 26.8 MB distinct.
//
// Sharing: a complete frame whose array equals one already kept (same length, same bytes) points its vector at the
// kept array (begin, end = capacity end = kept + n) and frees its own. Kept arrays carry a reference count (host
// side); free (sub_825DD1B0, reached by delete and the vector destructor) of a kept array only drops a reference and
// frees it with the last one. Nothing else changes: every frame reads the same bytes as before, and the arrays are
// only read after loading (checked on the PC: bejeweled3_pam_share_verify_s rehashes every kept array and logs any
// that changed). The duplicate is freed at once, so the next frame's array reuses it: the peak drops too.
//
// Hooks by link wrap (-Wl,--wrap): free is a localized native copy already (generated/hot), and the loader and the
// resize are called through their __imp__ symbols from other objects.

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>

#include "cpu/bejeweled3_hot_common.h"

REXCVAR_DEFINE_BOOL(bejeweled3_pam_share, true, "Bejeweled3",
                    "Memory: PopAnim frames with identical object states share one array (saves ~100 MB of heap)");
REXCVAR_DEFINE_INT32(bejeweled3_pam_share_verify_s, 0, "Bejeweled3",
                     "Test: every N seconds rehash every shared PopAnim array and log any that changed (0 = off)");

extern "C" REX_FUNC(__real_sub_825DD1B0);           // free
extern "C" REX_FUNC(__real___imp__sub_82433808);    // PopAnim LoadSpriteDef
extern "C" REX_FUNC(__real___imp__sub_82429B08);    // std::vector<PAObjectPos>::resize

namespace {

using bejeweled3::hot::Raw;

constexpr uint32_t kLo = 0x40000000u, kHi = 0x4C000000u;  // the game heap (v40 slots of the compact window)
constexpr uint32_t kFrame = 36, kMaxArray = 1u << 20;

struct Kept {
  uint32_t size;
  uint32_t refs;
  uint64_t key;
};

std::mutex g_mutex;
std::unordered_map<uint32_t, Kept>* g_kept = nullptr;      // kept array -> its entry
std::unordered_map<uint64_t, uint32_t>* g_by_key = nullptr; // content key -> kept array
std::atomic<std::atomic<uint32_t>*> g_bits{nullptr};       // 1 bit per 16 bytes of [kLo, kHi): a kept array starts here
uint64_t g_saved = 0, g_shared = 0, g_kept_bytes = 0, g_defs = 0;
thread_local uint32_t t_def = 0;  // the sprite def LoadSpriteDef is filling on this thread

uint32_t Ld32(uint8_t* base, uint32_t a) {
  uint32_t v;
  std::memcpy(&v, Raw(base, a), 4);
  return __builtin_bswap32(v);
}
void St32(uint8_t* base, uint32_t a, uint32_t v) {
  v = __builtin_bswap32(v);
  std::memcpy(Raw(base, a), &v, 4);
}

uint64_t Key(const uint8_t* p, uint32_t n) {
  uint64_t h = 0x9E3779B97F4A7C15ull ^ n;
  uint32_t i = 0;
  for (; i + 8 <= n; i += 8) {
    uint64_t w;
    std::memcpy(&w, p + i, 8);
    h = (h ^ w) * 0xFF51AFD7ED558CCDull;
    h ^= h >> 29;
  }
  for (; i < n; ++i) h = (h ^ p[i]) * 0x100000001B3ull;
  return h ^ (h >> 32);
}

bool BitTest(uint32_t a) {
  std::atomic<uint32_t>* bits = g_bits.load(std::memory_order_acquire);
  if (!bits || a < kLo || a >= kHi || (a & 15)) return false;
  const uint32_t i = (a - kLo) >> 4;
  return (bits[i >> 5].load(std::memory_order_relaxed) >> (i & 31)) & 1;
}
void BitSet(uint32_t a, bool on) {
  const uint32_t i = (a - kLo) >> 4;
  std::atomic<uint32_t>* bits = g_bits.load(std::memory_order_relaxed);
  if (on) bits[i >> 5].fetch_or(1u << (i & 31), std::memory_order_relaxed);
  else bits[i >> 5].fetch_and(~(1u << (i & 31)), std::memory_order_relaxed);
}

// Calls the guest's free on a: every register the caller may still hold is kept.
void GuestFree(PPCContext& ctx, uint8_t* base, uint32_t a) {
  constexpr size_t kOff = offsetof(PPCContext, r3), kEnd = offsetof(PPCContext, fpscr);
  alignas(16) uint8_t saved[kEnd - kOff];
  std::memcpy(saved, reinterpret_cast<uint8_t*>(&ctx) + kOff, sizeof saved);
  ctx.r3.u64 = a;
  __real_sub_825DD1B0(ctx, base);
  std::memcpy(reinterpret_cast<uint8_t*>(&ctx) + kOff, saved, sizeof saved);
}

void VerifyLoop(uint8_t* base);

// Frame f (guest address of its 36 bytes): share its array if one with the same bytes is kept, else keep it.
void ShareFrame(PPCContext& ctx, uint8_t* base, uint32_t f) {
  const uint32_t b = Ld32(base, f), e = Ld32(base, f + 4);
  if (!b || e <= b || e - b > kMaxArray || b < kLo || e > kHi || (b & 15)) return;
  const uint32_t n = e - b;
  uint32_t dup = 0;
  {
    std::lock_guard lock(g_mutex);
    if (!g_kept) {
      g_kept = new std::unordered_map<uint32_t, Kept>();
      g_by_key = new std::unordered_map<uint64_t, uint32_t>();
      g_bits.store(new std::atomic<uint32_t>[(kHi - kLo) >> 9](), std::memory_order_release);
      if (REXCVAR_GET(bejeweled3_pam_share_verify_s) > 0) std::thread(VerifyLoop, base).detach();
    }
    if (g_kept->count(b)) return;  // already kept (this frame or one sharing with it)
    const uint64_t key = Key(Raw(base, b), n);
    auto k = g_by_key->find(key);
    if (k != g_by_key->end()) {
      const uint32_t x = k->second;
      Kept& kept = g_kept->at(x);
      if (kept.size != n || std::memcmp(Raw(base, x), Raw(base, b), n) != 0) return;  // a key collision: own copy
      St32(base, f, x);
      St32(base, f + 4, x + n);
      St32(base, f + 8, x + n);
      ++kept.refs;
      dup = b;
      g_saved += n;
      ++g_shared;
    } else {
      g_kept->emplace(b, Kept{n, 1, key});
      g_by_key->emplace(key, b);
      BitSet(b, true);
      g_kept_bytes += n;
    }
  }
  if (dup) GuestFree(ctx, base, dup);
}

void VerifyLoop(uint8_t* base) {
  for (;;) {
    std::this_thread::sleep_for(std::chrono::seconds(REXCVAR_GET(bejeweled3_pam_share_verify_s)));
    uint64_t n = 0, bad = 0;
    {
      std::lock_guard lock(g_mutex);
      for (const auto& [a, k] : *g_kept) {
        ++n;
        if (Key(Raw(base, a), k.size) != k.key) {
          if (++bad <= 8) REXLOG_ERROR("[pam_share] VERIFY: kept array {:08X} ({} bytes, {} refs) changed", a,
                                       k.size, k.refs);
        }
      }
    }
    REXLOG_INFO("[pam_share] verify: {} kept arrays, {} changed", n, bad);
  }
}

}  // namespace

// free: a kept array is freed with its last reference.
extern "C" REX_FUNC(__wrap_sub_825DD1B0) {
  const uint32_t a = ctx.r3.u32;
  if (BitTest(a)) {
    std::unique_lock lock(g_mutex);
    auto it = g_kept->find(a);
    if (it != g_kept->end()) {
      if (--it->second.refs > 0) return;
      auto k = g_by_key->find(it->second.key);
      if (k != g_by_key->end() && k->second == a) g_by_key->erase(k);
      g_kept_bytes -= it->second.size;
      g_kept->erase(it);
      BitSet(a, false);
    }
  }
  __real_sub_825DD1B0(ctx, base);
}

// vector<PAObjectPos>::resize(this r3, n r4), called only by LoadSpriteDef's frame loop for frame k: frame k-1 is
// complete.
extern "C" REX_FUNC(__wrap___imp__sub_82429B08) {
  if (const uint32_t def = t_def) {
    const uint32_t v = ctx.r3.u32, fb = Ld32(base, def + 4), fe = Ld32(base, def + 8);
    if (v > fb && v < fe && (v - fb) % kFrame == 0) ShareFrame(ctx, base, v - kFrame);
  }
  __real___imp__sub_82429B08(ctx, base);
}

// LoadSpriteDef(this r3, buffer r4, sprite def r5) -> r3 = ok. Afterwards every frame (the last one above all).
extern "C" REX_FUNC(__wrap___imp__sub_82433808) {
  if (!REXCVAR_GET(bejeweled3_pam_share)) {
    __real___imp__sub_82433808(ctx, base);
    return;
  }
  const uint32_t def = ctx.r5.u32, outer = t_def;
  t_def = def;
  __real___imp__sub_82433808(ctx, base);
  t_def = outer;
  const uint32_t fb = Ld32(base, def + 4), fe = Ld32(base, def + 8);
  if (fe > fb && (fe - fb) % kFrame == 0)
    for (uint32_t f = fb; f < fe; f += kFrame) ShareFrame(ctx, base, f);
  std::lock_guard lock(g_mutex);
  if ((++g_defs & 63) == 0 || (fe - fb) / kFrame >= 200)
    REXLOG_INFO("[pam_share] {} sprite defs: {} frames shared, {:.1f} MB freed, {:.1f} MB kept", g_defs, g_shared,
                g_saved / 1048576.0, g_kept_bytes / 1048576.0);
}
