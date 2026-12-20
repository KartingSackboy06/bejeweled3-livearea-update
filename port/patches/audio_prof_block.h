// bejeweled3-vita (apply_vita_audio_prof.py, AUDIO DIAG 2026-12-18, temporary): inclusive time and call counts of the
// guest XAudio2 / FMOD functions on the audio threads, plus the peak meter's buffer shapes. One report every 10 s:
// "[auprof] ...". Off unless ux0:data/bejeweled3/auprof.txt exists.
#pragma once
#if defined(__vita__)
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <atomic>
#include <cstdio>
#include <cstring>
void Bj3AuProfReport(const char* line);  // bejeweled3_frame_hooks.cpp
namespace bejeweled3::auprof {
inline void MeterReport();
inline constexpr int kSlots = 14;
inline const uint32_t kAddr[kSlots] = {0x828BD8B8, 0x82861710, 0x828B1F30, 0x828BCD58, 0x82864330, 0x828BED70, 0x8288E068,
                                       0x828C6158, 0x828AFB28, 0x82868590, 0x82860FB8, 0x8287A2D0, 0x828A9B78, 0x828ABCD8};
inline std::atomic<uint32_t> g_calls[kSlots];
inline std::atomic<uint64_t> g_us[kSlots];
inline std::atomic<uint64_t> g_meter_floats{0}, g_last{0};
inline std::atomic<uint32_t> g_meter_ch[9], g_meter_nmax{0};
// This thread's CPU time in microseconds (the kernel's runClocks): time preempted does not count.
inline uint64_t CpuUs() {
  SceKernelThreadInfo info{};
  info.size = sizeof(info);
  if (sceKernelGetThreadInfo(0, &info) < 0) return 0;
  return info.runClocks;
}
inline bool On() {
  static const bool on = [] {
    FILE* f = std::fopen("ux0:data/bejeweled3/auprof.txt", "r");
    if (f) std::fclose(f);
    return f != nullptr;
  }();
  return on;
}
inline void Report(uint64_t now) {
  uint64_t last = g_last.load(std::memory_order_relaxed);
  if (!last) { g_last.compare_exchange_strong(last, now); return; }
  if (now - last < 10'000'000 || !g_last.compare_exchange_strong(last, now)) return;
  char buf[1400];
  int o = std::snprintf(buf, sizeof(buf), "[auprof] 10 s (calls, wall ms inclusive):");
  for (int i = 0; i < kSlots; ++i) {
    const uint32_t c = g_calls[i].exchange(0);
    const uint64_t us = g_us[i].exchange(0);
    o += std::snprintf(buf + o, sizeof(buf) - o, " %08X %u %.0f", kAddr[i], c, us / 1000.0);
  }
  o += std::snprintf(buf + o, sizeof(buf) - o, " | meter floats %llu, n max %u, ch",
                     (unsigned long long)g_meter_floats.exchange(0), g_meter_nmax.exchange(0));
  for (int c = 0; c < 9; ++c) o += std::snprintf(buf + o, sizeof(buf) - o, " %d:%u", c, g_meter_ch[c].exchange(0));
  Bj3AuProfReport(buf);
  MeterReport();
}
// Timed by wall clock: only the short per-voice functions (preemption inside one call is rare).
inline bool Timed(int s) { return s == 2 || s == 3 || s == 4 || s == 5; }
inline uint64_t NowUs() { return sceKernelGetProcessTimeWide(); }
struct Scope {
  int slot;
  uint64_t t0;
  explicit Scope(int s) : slot(On() ? s : -1), t0(slot >= 0 && Timed(s) ? NowUs() : 0) {}
  ~Scope() {
    if (slot < 0) return;
    g_calls[slot].fetch_add(1, std::memory_order_relaxed);
    if (Timed(slot)) g_us[slot].fetch_add(NowUs() - t0, std::memory_order_relaxed);
    Report(sceKernelGetProcessTimeWide());
  }
};
// Per meter call: the DSP node (dest), whether its buffer is all zeros, and the caller (lr).
inline std::atomic<uint32_t> g_meter_zero{0}, g_scan_n{0}, g_src_region[16];
inline std::atomic<uint64_t> g_scan_us{0}, g_scan_floats{0};
inline volatile uint32_t g_scan_sink;
inline uint32_t g_nodes[256], g_node_nz[256], g_node_calls[256], g_node_ch[256];
inline uint32_t g_lrs[8], g_lr_calls[8];
inline std::atomic<int> g_meter_lock{0};
inline void Meter(PPCContext& ctx, uint8_t* base) {
  if (!On()) return;
  const uint32_t src = ctx.r4.u32, n = ctx.r5.u32, ch = ctx.r6.u32;
  const uint32_t dest = ctx.r7.u32 ? ctx.r7.u32 : ctx.r3.u32, lr = uint32_t(ctx.lr);
  g_meter_floats.fetch_add(uint64_t(n) * ch, std::memory_order_relaxed);
  g_meter_ch[ch < 8 ? ch : 8].fetch_add(1, std::memory_order_relaxed);
  uint32_t m = g_meter_nmax.load(std::memory_order_relaxed);
  while (n > m && !g_meter_nmax.compare_exchange_weak(m, n)) {}
  bool nz = false;
  if (src && ch && n <= 4096) {
    const uint32_t* p = reinterpret_cast<const uint32_t*>(::rex::memory::GuestPtr(base, src));
    for (uint32_t i = 0; i < n * ch && !nz; ++i) nz = (p[i] & 0xFFFFFF7Fu) != 0;  // big-endian: sign bit is byte 0 bit 7
  }
  if (!nz) g_meter_zero.fetch_add(1, std::memory_order_relaxed);
  g_src_region[(src >> 28) & 15].fetch_add(1, std::memory_order_relaxed);
  if (src && ch && n <= 4096 && (g_scan_n.fetch_add(1, std::memory_order_relaxed) & 31) == 0) {
    const uint32_t* p = reinterpret_cast<const uint32_t*>(::rex::memory::GuestPtr(base, src));
    const uint64_t t0 = sceKernelGetProcessTimeWide();
    uint32_t acc = 0;
    for (int rep = 0; rep < 8; ++rep)
      for (uint32_t i = 0; i < n * ch; ++i) acc |= p[i] & 0x7FFFFFFFu;
    const uint64_t t1 = sceKernelGetProcessTimeWide();
    g_scan_sink = acc;
    g_scan_us.fetch_add(t1 - t0, std::memory_order_relaxed);
    g_scan_floats.fetch_add(uint64_t(n) * ch * 8, std::memory_order_relaxed);
  }
  int z = 0;
  if (!g_meter_lock.compare_exchange_strong(z, 1)) return;
  for (int i = 0; i < 256; ++i) {
    if (g_nodes[i] == dest || g_nodes[i] == 0) {
      g_nodes[i] = dest; ++g_node_calls[i]; g_node_ch[i] = ch; if (nz) ++g_node_nz[i];
      break;
    }
  }
  for (int i = 0; i < 8; ++i) {
    if (g_lrs[i] == lr || g_lrs[i] == 0) { g_lrs[i] = lr; ++g_lr_calls[i]; break; }
  }
  g_meter_lock.store(0);
}
inline void MeterReport() {
  int z = 0;
  while (!g_meter_lock.compare_exchange_weak(z, 1)) z = 0;
  char buf[1400];
  int nodes = 0, silent = 0;
  for (int i = 0; i < 256 && g_nodes[i]; ++i) { ++nodes; if (!g_node_nz[i]) ++silent; }
  {
    const uint64_t us = g_scan_us.exchange(0), fl = g_scan_floats.exchange(0);
    int q = std::snprintf(buf, sizeof(buf), "[auprof] scan test: %.1f ns per float (%llu floats); buffer regions",
                          fl ? us * 1000.0 / fl : 0.0, (unsigned long long)fl);
    for (int r = 0; r < 16; ++r) { const uint32_t c = g_src_region[r].exchange(0); if (c) q += std::snprintf(buf + q, sizeof(buf) - q, " %X0000000:%u", r, c); }
    (void)q;
    Bj3AuProfReport(buf);
  }
  int o = std::snprintf(buf, sizeof(buf), "[auprof] meter: %u calls on silent buffers; %d nodes, %d always silent; callers",
                        g_meter_zero.exchange(0), nodes, silent);
  for (int i = 0; i < 8 && g_lrs[i]; ++i) o += std::snprintf(buf + o, sizeof(buf) - o, " %08X:%u", g_lrs[i], g_lr_calls[i]);
  o += std::snprintf(buf + o, sizeof(buf) - o, "; nodes (calls/nonzero/ch)");
  for (int i = 0; i < 256 && g_nodes[i] && o < 1300; ++i)
    o += std::snprintf(buf + o, sizeof(buf) - o, " %08X %u/%u/%u", g_nodes[i], g_node_calls[i], g_node_nz[i], g_node_ch[i]);
  std::memset(g_nodes, 0, sizeof(g_nodes)); std::memset(g_node_nz, 0, sizeof(g_node_nz));
  std::memset(g_node_calls, 0, sizeof(g_node_calls)); std::memset(g_lrs, 0, sizeof(g_lrs));
  std::memset(g_lr_calls, 0, sizeof(g_lr_calls));
  g_meter_lock.store(0);
  Bj3AuProfReport(buf);
}
}  // namespace bejeweled3::auprof
#define BJ3_AUPROF(slot) ::bejeweled3::auprof::Scope bj3_auprof_scope_(slot)
#else
#define BJ3_AUPROF(slot) do {} while (0)
#endif
