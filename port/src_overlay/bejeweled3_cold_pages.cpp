// Cold-page probe (Linux reference build only; Vita port planning, port/OPTIMIZATIONS.md "Memory").
//
// Question: how much guest memory does the game touch once and then never again? That memory (above all the
// game's own copies of textures already uploaded to the GPU) is what the Vita, with 365 MB for everything, could
// evict. The probe answers it by protection: every bejeweled3_cold_pages_s seconds (after a warm-up) every touched
// page of the probed regions is made PROT_NONE; the first access from any thread (guest code, renderer, audio)
// faults, the handler restores read/write and marks the page hot for that round. A page that stays unmarked for
// several rounds was not read or written at all in that time.
//
// Regions: guest physical memory (one page is visible at five host addresses: the A0, C0 and E0 views, E0 shifted
// by 0x1000, the physical base, and the 0x7F000000 GPU-writeback alias of its first 16 MB; all five are protected
// and restored together) and the 64K virtual heap (0x40000000-0x7EFFFFFF). The xex image is left alone.
// Touched = present in /proc/self/pagemap through any view.
//
// It only observes: protection never changes a byte, and a restored page is exactly as it was. It slows the run
// (one fault per hot page per round), so it is a measurement build setting, never on in a gate run.

#if defined(__linux__)

#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>
#include <rex/system/kernel_state.h>

#include "bejeweled3_capture.h"

REXCVAR_DEFINE_INT32(bejeweled3_cold_pages_s, 0, "Bejeweled3",
                     "Measurement: seconds between cold-page probe rounds (Linux; 0 = off). Slows the game.");
REXCVAR_DEFINE_INT32(bejeweled3_cold_pages_warmup_s, 90, "Bejeweled3",
                     "Measurement: seconds after start before the first cold-page round");
REXCVAR_DEFINE_STRING(bejeweled3_cold_pages_dump, "", "Bejeweled3",
                      "Measurement: after round 3, write the pages cold for 3 rounds to this file (physical pages, "
                      "then v40 heap pages; read through /proc/self/mem, so the probe sees no access). Empty = off");

namespace {

constexpr uint64_t kPage = 4096;
constexpr uint64_t kPhysPages = 0x20000000ull / kPage;        // 512 MB
constexpr uint64_t kV40Start = 0x40000000ull, kV40End = 0x7F000000ull;
constexpr uint64_t kV40Pages = (kV40End - kV40Start) / kPage;

uint8_t* g_vbase = nullptr;
uint8_t* g_pbase = nullptr;
// Per page: 1 = managed by the probe (may be protected), hot round number in g_hot (0 = never hot).
std::vector<std::atomic<uint8_t>>* g_phys_armed = nullptr;
std::vector<std::atomic<uint8_t>>* g_v40_armed = nullptr;
std::vector<std::atomic<uint16_t>>* g_phys_hot = nullptr;
std::vector<std::atomic<uint16_t>>* g_v40_hot = nullptr;
std::atomic<uint16_t> g_round{0};
std::atomic<uint64_t> g_faults{0};
struct sigaction g_old_segv {};

// Host addresses of physical page p in every view.
int PhysViews(uint64_t p, uint8_t* out[5]) {
  const uint64_t off = p * kPage;
  int n = 0;
  out[n++] = g_pbase + off;
  out[n++] = g_vbase + 0xA0000000ull + off;
  out[n++] = g_vbase + 0xC0000000ull + off;
  if (off >= 0x1000) out[n++] = g_vbase + 0xE0000000ull + off - 0x1000;
  if (off < 0x01000000) out[n++] = g_vbase + 0x7F000000ull + off;
  return n;
}

// Which probed page a faulting host address belongs to: 0 = none, 1 = physical, 2 = v40.
int Classify(uintptr_t a, uint64_t* page) {
  const uintptr_t v = reinterpret_cast<uintptr_t>(g_vbase), pb = reinterpret_cast<uintptr_t>(g_pbase);
  auto in = [&](uintptr_t lo, uint64_t size) { return a >= lo && a < lo + size; };
  if (in(pb, 0x20000000)) { *page = (a - pb) / kPage; return 1; }
  if (in(v + 0xA0000000ull, 0x20000000)) { *page = (a - v - 0xA0000000ull) / kPage; return 1; }
  if (in(v + 0xC0000000ull, 0x20000000)) { *page = (a - v - 0xC0000000ull) / kPage; return 1; }
  if (in(v + 0xE0000000ull, 0x20000000 - 0x1000)) { *page = (a - v - 0xE0000000ull + 0x1000) / kPage; return 1; }
  if (in(v + 0x7F000000ull, 0x01000000)) { *page = (a - v - 0x7F000000ull) / kPage; return 1; }
  if (in(v + kV40Start, kV40End - kV40Start)) { *page = (a - v - kV40Start) / kPage; return 2; }
  return 0;
}

void OnSegv(int sig, siginfo_t* info, void* uctx) {
  uint64_t page = 0;
  const int kind = g_vbase ? Classify(reinterpret_cast<uintptr_t>(info->si_addr), &page) : 0;
  if (kind == 1 && (*g_phys_armed)[page].load(std::memory_order_acquire)) {
    uint8_t* views[5];
    const int n = PhysViews(page, views);
    for (int i = 0; i < n; ++i) mprotect(views[i], kPage, PROT_READ | PROT_WRITE);
    (*g_phys_hot)[page].store(g_round.load(std::memory_order_relaxed), std::memory_order_relaxed);
    g_faults.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  if (kind == 2 && (*g_v40_armed)[page].load(std::memory_order_acquire)) {
    mprotect(g_vbase + kV40Start + page * kPage, kPage, PROT_READ | PROT_WRITE);
    (*g_v40_hot)[page].store(g_round.load(std::memory_order_relaxed), std::memory_order_relaxed);
    g_faults.fetch_add(1, std::memory_order_relaxed);
    return;
  }
  // Not ours: the SDK's handler (guest access violations, its own watches).
  if (g_old_segv.sa_flags & SA_SIGINFO) {
    g_old_segv.sa_sigaction(sig, info, uctx);
  } else if (g_old_segv.sa_handler != SIG_DFL && g_old_segv.sa_handler != SIG_IGN) {
    g_old_segv.sa_handler(sig);
  } else {
    signal(SIGSEGV, SIG_DFL);  // re-fault into the default action
  }
}

// Present bits of `pages` host pages from `addr` (this process).
std::vector<uint8_t> Present(int fd, const uint8_t* addr, uint64_t pages) {
  std::vector<uint64_t> ent(pages);
  std::vector<uint8_t> out(pages, 0);
  const off_t at = static_cast<off_t>(reinterpret_cast<uintptr_t>(addr) / kPage * 8);
  if (pread(fd, ent.data(), pages * 8, at) == static_cast<ssize_t>(pages * 8)) {
    for (uint64_t i = 0; i < pages; ++i) out[i] = (ent[i] >> 62) != 0;
  }
  return out;
}

void Report(uint16_t round) {
  // Cold for k rounds: touched once (armed), last hot round <= round - k.
  uint64_t armed_p = 0, armed_v = 0, cold_p[4] = {}, cold_v[4] = {};
  for (uint64_t p = 0; p < kPhysPages; ++p) {
    if (!(*g_phys_armed)[p].load(std::memory_order_relaxed)) continue;
    ++armed_p;
    const uint16_t h = (*g_phys_hot)[p].load(std::memory_order_relaxed);
    for (int k = 1; k <= 3; ++k) if (round >= k && h <= round - k) ++cold_p[k];
  }
  for (uint64_t p = 0; p < kV40Pages; ++p) {
    if (!(*g_v40_armed)[p].load(std::memory_order_relaxed)) continue;
    ++armed_v;
    const uint16_t h = (*g_v40_hot)[p].load(std::memory_order_relaxed);
    for (int k = 1; k <= 3; ++k) if (round >= k && h <= round - k) ++cold_v[k];
  }
  auto mb = [](uint64_t pages) { return double(pages * kPage) / (1 << 20); };
  REXLOG_INFO("[cold] round {} (game frame {}): faults so far {}; physical touched {:.1f} MB, not accessed for "
              "1/2/3 rounds {:.1f}/{:.1f}/{:.1f} MB; v40 heap touched {:.1f} MB, cold 1/2/3 {:.1f}/{:.1f}/{:.1f} MB",
              round, g_bejeweled3_game_frames.load(), g_faults.load(), mb(armed_p), mb(cold_p[1]), mb(cold_p[2]),
              mb(cold_p[3]), mb(armed_v), mb(cold_v[1]), mb(cold_v[2]), mb(cold_v[3]));
}

// The pages cold for 3 rounds, raw, to `path`: compressibility of what the Vita would swap out.
void Dump(uint16_t round, const std::string& path) {
  const int mem = open("/proc/self/mem", O_RDONLY);
  const int out = open(path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
  if (mem < 0 || out < 0) {
    REXLOG_WARN("[cold] dump {}: cannot open", path);
    if (mem >= 0) close(mem);
    if (out >= 0) close(out);
    return;
  }
  uint8_t buf[kPage];
  uint64_t phys = 0, v40 = 0;
  for (uint64_t p = 0; p < kPhysPages; ++p) {
    if (!(*g_phys_armed)[p].load(std::memory_order_relaxed)) continue;
    if ((*g_phys_hot)[p].load(std::memory_order_relaxed) > round - 3) continue;
    const off_t at = static_cast<off_t>(reinterpret_cast<uintptr_t>(g_pbase + p * kPage));
    if (pread(mem, buf, kPage, at) == static_cast<ssize_t>(kPage) && write(out, buf, kPage) == ssize_t(kPage)) ++phys;
  }
  for (uint64_t p = 0; p < kV40Pages; ++p) {
    if (!(*g_v40_armed)[p].load(std::memory_order_relaxed)) continue;
    if ((*g_v40_hot)[p].load(std::memory_order_relaxed) > round - 3) continue;
    const off_t at = static_cast<off_t>(reinterpret_cast<uintptr_t>(g_vbase + kV40Start + p * kPage));
    if (pread(mem, buf, kPage, at) == static_cast<ssize_t>(kPage) && write(out, buf, kPage) == ssize_t(kPage)) ++v40;
  }
  close(mem);
  close(out);
  REXLOG_INFO("[cold] dump {}: {} physical + {} v40 pages ({:.1f} + {:.1f} MB)", path, phys, v40,
              double(phys * kPage) / (1 << 20), double(v40 * kPage) / (1 << 20));
}

void ProbeThread(int interval_s, int warmup_s) {
  std::this_thread::sleep_for(std::chrono::seconds(warmup_s));
  auto* memory = REX_KERNEL_MEMORY();
  if (!memory) return;
  g_vbase = memory->virtual_membase();
  g_pbase = memory->physical_membase();
  g_phys_armed = new std::vector<std::atomic<uint8_t>>(kPhysPages);
  g_v40_armed = new std::vector<std::atomic<uint8_t>>(kV40Pages);
  g_phys_hot = new std::vector<std::atomic<uint16_t>>(kPhysPages);
  g_v40_hot = new std::vector<std::atomic<uint16_t>>(kV40Pages);
  struct sigaction sa {};
  sa.sa_sigaction = OnSegv;
  sa.sa_flags = SA_SIGINFO | SA_NODEFER;
  sigemptyset(&sa.sa_mask);
  sigaction(SIGSEGV, &sa, &g_old_segv);
  const int fd = open("/proc/self/pagemap", O_RDONLY);
  REXLOG_INFO("[cold] probe on: every {} s after {} s (vbase {}, pbase {})", interval_s, warmup_s,
              static_cast<void*>(g_vbase), static_cast<void*>(g_pbase));
  for (;;) {
    const uint16_t round = g_round.fetch_add(1, std::memory_order_relaxed) + 1;
    // Physical: touched through any view.
    std::vector<uint8_t> touched(kPhysPages, 0);
    {
      const uint8_t* bases[] = {g_pbase, g_vbase + 0xA0000000ull, g_vbase + 0xC0000000ull};
      for (const uint8_t* b : bases) {
        const auto pr = Present(fd, b, kPhysPages);
        for (uint64_t i = 0; i < kPhysPages; ++i) touched[i] |= pr[i];
      }
      const auto e0 = Present(fd, g_vbase + 0xE0000000ull, kPhysPages - 1);
      for (uint64_t i = 0; i + 1 < kPhysPages; ++i) touched[i + 1] |= e0[i];
      const auto wb = Present(fd, g_vbase + 0x7F000000ull, 0x01000000 / kPage);
      for (uint64_t i = 0; i < wb.size(); ++i) touched[i] |= wb[i];
    }
    for (uint64_t p = 0; p < kPhysPages; ++p) {
      if (!touched[p]) continue;
      (*g_phys_armed)[p].store(1, std::memory_order_release);
      uint8_t* views[5];
      const int n = PhysViews(p, views);
      for (int i = 0; i < n; ++i) mprotect(views[i], kPage, PROT_NONE);
    }
    const auto v40 = Present(fd, g_vbase + kV40Start, kV40Pages);
    for (uint64_t p = 0; p < kV40Pages; ++p) {
      if (!v40[p]) continue;
      (*g_v40_armed)[p].store(1, std::memory_order_release);
      mprotect(g_vbase + kV40Start + p * kPage, kPage, PROT_NONE);
    }
    std::this_thread::sleep_for(std::chrono::seconds(interval_s));
    Report(round);
    if (round == 3 && !REXCVAR_GET(bejeweled3_cold_pages_dump).empty()) {
      Dump(round, REXCVAR_GET(bejeweled3_cold_pages_dump));
    }
  }
}

struct Starter {
  Starter() {
    std::thread([] {
      // cvars are parsed after static initialisation: wait for the game to present a frame.
      while (g_bejeweled3_game_frames.load(std::memory_order_relaxed) == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(200));
      }
      const int interval = REXCVAR_GET(bejeweled3_cold_pages_s);
      if (interval > 0) ProbeThread(interval, REXCVAR_GET(bejeweled3_cold_pages_warmup_s));
    }).detach();
  }
} g_starter;

}  // namespace

#endif  // __linux__
