/**
 * @file        rex/core/memory_vita.cpp
 * @brief       rex::memory (VirtualAlloc-style reserve / commit / protect) on the PS Vita, without kuKernelMemCommit
 *
 * The guest window (xmemory.cpp, compact layout: port/OPTIMIZATIONS.md M2) needs what Windows calls reserve and
 * commit: address space first, RAM only for pages the guest allocates.
 *
 * kubridge's own reserve/commit (kuKernelMemReserve + kuKernelMemCommit) cannot be used: tested on the console
 * (2026-12-15, port/tests/kubridge_exit_test), committing in a kubridge reservation, even 4 MB, makes the system hang
 * when the app is closed (the shell waits forever for the process to go; freeing it from the app hangs too). The port
 * must run with the stock plugin, so this file does not commit through kubridge at all:
 *
 *   address space   found once at start with kuKernelMemReserve at no fixed address (the kernel's lowest free range;
 *                   safe) by halving the size until it fits, then freed at once: the window goes at the TOP of that
 *                   free span, so the kernel's lowest-first allocations (thread stacks, GPU blocks) stay below it.
 *                   Console: 1120 MB free at 0x89200000, a 736 MB window at 0xA1200000.
 *   commit          an ordinary USER_RW memblock per 64 KB chunk at its fixed address (kuKernelAllocMemBlock,
 *                   HAS_VBASE + HAS_PID), zeroed; ordinary blocks are freed normally when the app is closed
 *                   (tested). 1,980 such blocks in 610 ms on the console, until the test app's memory ran out.
 *   decommit        the chunk's block is freed when its last page is decommitted.
 *   protect         kept in the page table (what QueryProtect and the guest see) but not enforced by the MMU:
 *                   kubridge's protect rewrites the same page records as its commit. Only a guest write the 360
 *                   would have faulted on (guard pages, read-only sections) behaves differently.
 *
 * Fixed-address calls outside a range known to be free PANIC the kernel (the console restarts): only the probed span
 * is ever used. The per-4 KB table the guest sees is as before (committed state, protection, a recommitted page reads
 * as zero). An uncommitted chunk is unmapped address space, so stray accesses there still fault.
 * Every 512 block calls the log gives the counts, logical vs physical commit and the newlib heap in use.
 *
 * Commit on first touch (RexVitaCommitOnTouch, called by exception_handler_vita.cpp when no handler claimed a data
 * abort): the guest reads memory it never allocated (console run 4, 2026-12-15: a read at guest 0x40E90050 in the
 * v40 heap's slot). The PC reference makes every non-guard slot of the compact window read-write at start
 * (xmemory.cpp MapCompactWindow, Linux), so such reads give zeros there; under kubridge's reservation the kernel
 * most likely paged them in by itself. Here the chunk is allocated (zeroed) and the access retried, in the ranges
 * xmemory enables (the window minus the MMIO slot and the guard slots). The guest's page table is not changed.
 *
 * No file mappings: the compact window does not use views (CreateFileMappingHandle fails, as on a PC with
 * --guest_window_compact the views are never created).
 */

#include <rex/platform.h>

static_assert(REX_PLATFORM_VITA, "This file is PS Vita-only");

#include <rex/logging.h>
#include <rex/memory/utils.h>

#include <kubridge.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>

#include <malloc.h>

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <memory>
#include <mutex>
#include <vector>

namespace rex::memory {

namespace {

constexpr size_t kPage = 4096;
constexpr size_t kChunk = 64 * 1024;  // one memblock each (see the header)
constexpr size_t kPagesPerChunk = kChunk / kPage;
#ifdef REX_VITA_EAGER_COMMIT
constexpr bool kLazyCommit = false;
#else
constexpr bool kLazyCommit = true;  // see Commit()
#endif

struct Reservation {
  uintptr_t base = 0;
  size_t size = 0;
  std::unique_ptr<uint8_t[]> pages;  // what the guest sees: 0 = reserved, else 1 + PageAccess
  std::unique_ptr<SceUID[]> chunks;  // the memblock backing each chunk, or -1
};

std::mutex g_mutex;
std::vector<Reservation> g_reservations;

// The free span of user address space (probed once) and how much of it the reservations took, from the top.
uintptr_t g_span_base = 0, g_span_size = 0, g_span_used = 0;

uint64_t g_calls = 0, g_allocs = 0, g_frees = 0, g_blocks = 0;
// Commit on first touch: the ranges where it applies (xmemory sets them), and what it did.
struct TouchRange {
  uintptr_t begin, end;
  bool on;
};
std::vector<TouchRange> g_touch;  // later entries win
uint64_t g_touch_commits = 0;
uintptr_t g_touch_first = 0;
int64_t g_physical = 0, g_logical = 0;

extern "C" unsigned RexVitaBigAllocs(uint32_t* sizes, uint32_t* callers, unsigned max);  // vita_runtime.c
unsigned g_big_logged = 0;

void NoteCall() {
  if ((++g_calls % 512) == 0) {
    const struct mallinfo mi = mallinfo();
    REXSYS_INFO("[mem] blocks {} (allocs {}, frees {}); guest committed {} MB logical, {} MB physical; touch commits "
                "{} (first at 0x{:08X}); newlib heap in use {} MB of {} MB arena",
                g_blocks, g_allocs, g_frees, g_logical >> 20, g_physical >> 20, g_touch_commits, g_touch_first,
                static_cast<uint32_t>(mi.uordblks) >> 20, static_cast<uint32_t>(mi.arena) >> 20);
    // The host allocations of 1 MB or more since the last line (callers: load addresses; see vita_runtime.c).
    uint32_t sizes[96], callers[96];
    const unsigned total = RexVitaBigAllocs(sizes, callers, 96);
    for (unsigned i = g_big_logged; i < total && i < 96; ++i) {
      REXSYS_INFO("[mem] host allocation {} KB from 0x{:08X}", sizes[i] >> 10, callers[i]);
    }
    if (total > g_big_logged) g_big_logged = total < 96 ? total : 96;
  }
}

// An ordinary memblock at a fixed address inside the probed span. -1 on failure (logged).
SceUID AllocChunk(uintptr_t a) {
  ++g_allocs;
  NoteCall();
  SceKernelAllocMemBlockKernelOpt o;
  std::memset(&o, 0, sizeof(o));
  o.size = sizeof(o);
  o.attr = 0x1 | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PID;  // HAS_VBASE | HAS_PID
  o.field_C = static_cast<SceUInt32>(a);
  o.pid = sceKernelGetProcessId();
  const SceUID uid = kuKernelAllocMemBlock("rex_guest", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, kChunk, &o);
  void* got = nullptr;
  if (uid < 0 || sceKernelGetMemBlockBase(uid, &got) < 0 || reinterpret_cast<uintptr_t>(got) != a) {
    REXSYS_ERROR("guest chunk at 0x{:08X}: kuKernelAllocMemBlock 0x{:08X} (at {})", a, static_cast<uint32_t>(uid),
                 got);
    if (uid >= 0) sceKernelFreeMemBlock(uid);
    return -1;
  }
  std::memset(got, 0, kChunk);  // committed memory reads as zero
  ++g_blocks;
  g_physical += kChunk;
  return uid;
}

void FreeChunk(SceUID uid) {
  ++g_frees;
  NoteCall();
  sceKernelFreeMemBlock(uid);
  --g_blocks;
  g_physical -= kChunk;
}

// The largest free range of user address space, found with reserves at no fixed address only, freed at once.
void ProbeSpan() {
  if (g_span_size) return;
  uintptr_t base = 0, span = 0;
  for (uintptr_t step = 0x40000000u; step >= 0x00100000u; step >>= 1) {
    void* at = nullptr;
    const SceUID u = kuKernelMemReserve(&at, span + step, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW);
    if (u >= 0) {
      span += step;
      base = reinterpret_cast<uintptr_t>(at);
      sceKernelFreeMemBlock(u);
    }
  }
  g_span_base = base;
  g_span_size = span;
  REXSYS_INFO("[mem] free user address space: {} MB at 0x{:08X} (the guest window goes at its top)", span >> 20,
              base);
}

Reservation* Find(uintptr_t address, size_t length) {
  for (auto& r : g_reservations) {
    if (address >= r.base && address + length <= r.base + r.size) return &r;
  }
  return nullptr;
}

bool Aligned(uintptr_t a, size_t len) {
  return (a % kPage) == 0 && (len % kPage) == 0;
}

void* Reserve(size_t length) {
  length = (length + kChunk - 1) & ~(kChunk - 1);
  ProbeSpan();
  // From the top of the span down, 1 MB aligned; never below the span's base.
  const uintptr_t top = g_span_base + g_span_size - g_span_used;
  if (top < g_span_base + length) {
    REXSYS_ERROR("reserve 0x{:X}: only {} MB of free address space left (span {} MB at 0x{:08X}); kubridge v0.3.1 "
                 "installed?",
                 length, (top - g_span_base) >> 20, g_span_size >> 20, g_span_base);
    return nullptr;
  }
  const uintptr_t base = (top - length) & ~uintptr_t(0xFFFFF);
  if (base < g_span_base) return nullptr;
  g_span_used = g_span_base + g_span_size - base;
  Reservation r;
  r.base = base;
  r.size = length;
  r.pages.reset(new uint8_t[length / kPage]());
  r.chunks.reset(new SceUID[length / kChunk]);
  std::fill_n(r.chunks.get(), length / kChunk, SceUID(-1));
  g_reservations.push_back(std::move(r));
  return reinterpret_cast<void*>(base);
}

// Allocates the blocks of the chunks holding pages [first, first + count) that have none yet.
bool Back(Reservation& r, size_t first, size_t count) {
  const size_t c0 = first / kPagesPerChunk, c1 = (first + count - 1) / kPagesPerChunk;
  for (size_t c = c0; c <= c1; ++c) {
    if (r.chunks[c] >= 0) continue;
    const SceUID uid = AllocChunk(r.base + c * kChunk);
    if (uid < 0) return false;
    r.chunks[c] = uid;
  }
  return true;
}

// Commits [address, address + length) with `access` as VirtualAlloc(MEM_COMMIT) does: pages not committed yet read as
// zero, committed ones only change protection. A chunk's block is allocated at its first committed page.
bool Commit(Reservation& r, uintptr_t address, size_t length, PageAccess access) {
  const size_t first = (address - r.base) / kPage;
  const size_t count = length / kPage;
  const uint8_t want = 1 + static_cast<uint8_t>(access);
  // kNoAccess commits back nothing: the pages stay unmapped and every access faults, which is what such a commit
  // is for (AddVirtualMappedRange commits the MMIO ranges that way so their accesses reach the MMIO handler). With
  // the protection only recorded (see the header), a backed page would silently take those accesses instead.
  if (access == PageAccess::kNoAccess) {
    for (size_t i = 0; i < count; ++i) {
      if (r.pages[first + i] == 0) g_logical += kPage;
    }
    std::memset(&r.pages[first], want, count);
    return true;
  }
  // Lazy commit (2026-12-15, console run 9: the game commits 191 MB before its title screen and the next block
  // failed; the PC touches about half of what it commits): a chunk with no block yet gets none here, its pages are
  // only recorded. Its first access faults and RexVitaCommitOnTouch allocates the block (zeroed, as a commit reads).
  // Host code reading guest memory faults the same way; only the kernel writing into an unbacked chunk would fail
  // instead (file reads go through the bounce buffer, apply_vita_io_bounce.py). REX_VITA_EAGER_COMMIT=1: as before.
  if (!kLazyCommit && !Back(r, first, count)) return false;
  for (size_t i = 0; i < count; ++i) {
    const size_t k = first + i;
    if (r.pages[k] == 0 && r.chunks[k / kPagesPerChunk] >= 0) {
      // Back in a chunk that stayed allocated: it may hold what the guest wrote before it was decommitted. (A page
      // already committed keeps its contents, as VirtualAlloc does; one committed with kNoAccess had no backing
      // until Back() above, which gives zeroed blocks.)
      std::memset(reinterpret_cast<void*>(r.base + k * kPage), 0, kPage);
    }
    if (r.pages[k] == 0) g_logical += kPage;
  }
  std::memset(&r.pages[first], want, count);
  return true;
}

}  // namespace

void AndroidInitialize() {}
void AndroidShutdown() {}

size_t page_size() {
  return kPage;
}

size_t allocation_granularity() {
  return kPage;
}

bool IsWritableExecutableMemorySupported() {
  return false;  // no JIT: the game is statically recompiled
}

// IsWritableExecutableMemoryPreferred: memory.cpp's (the cvar); Supported above is false, so it is never used.

void* AllocFixed(void* base_address, size_t length, AllocationType allocation_type, PageAccess access) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const bool commit = allocation_type == AllocationType::kCommit ||
                      allocation_type == AllocationType::kReserveCommit;
  if (!base_address) {
    void* p = Reserve(length);
    if (!p || !commit) return p;
    Reservation* r = Find(reinterpret_cast<uintptr_t>(p), 0);
    const size_t len = (length + kPage - 1) & ~(kPage - 1);
    return Commit(*r, reinterpret_cast<uintptr_t>(p), len, access) ? p : nullptr;
  }
  const uintptr_t a = reinterpret_cast<uintptr_t>(base_address);
  if (!Aligned(a, length)) return nullptr;
  Reservation* r = Find(a, length);
  if (!r) {
    // A fixed address outside every reservation: not one this file placed, so it fails (the guest window always
    // allocates inside its reservation). Never call the kernel at an address not known to be free: it panics.
    return nullptr;
  }
  if (!commit) return base_address;  // already reserved
  return Commit(*r, a, length, access) ? base_address : nullptr;
}

bool DeallocFixed(void* base_address, size_t length, DeallocationType deallocation_type) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const uintptr_t a = reinterpret_cast<uintptr_t>(base_address);
  if (deallocation_type == DeallocationType::kRelease) {
    for (auto it = g_reservations.begin(); it != g_reservations.end(); ++it) {
      if (it->base == a) {
        for (size_t c = 0; c < it->size / kChunk; ++c) {
          if (it->chunks[c] >= 0) FreeChunk(it->chunks[c]);
        }
        for (size_t k = 0; k < it->size / kPage; ++k) {
          if (it->pages[k]) g_logical -= kPage;
        }
        // The address space stays counted as used (reservations are made once, at start).
        g_reservations.erase(it);
        return true;
      }
    }
    return false;
  }
  if (!Aligned(a, length)) return false;
  Reservation* r = Find(a, length);
  if (!r) return false;
  const size_t first = (a - r->base) / kPage, count = length / kPage;
  for (size_t i = 0; i < count; ++i) {
    if (r->pages[first + i] != 0) g_logical -= kPage;
  }
  std::memset(&r->pages[first], 0, count);
  // A chunk's block goes when none of its pages is committed any more.
  const size_t c0 = first / kPagesPerChunk, c1 = (first + count - 1) / kPagesPerChunk;
  for (size_t c = c0; c <= c1; ++c) {
    if (r->chunks[c] < 0) continue;
    bool any = false;
    for (size_t k = c * kPagesPerChunk; k < (c + 1) * kPagesPerChunk && !any; ++k) any = r->pages[k] != 0;
    if (!any) {
      FreeChunk(r->chunks[c]);
      r->chunks[c] = -1;
    }
  }
  return true;
}

bool Protect(void* base_address, size_t length, PageAccess access, PageAccess* out_old_access) {
  std::lock_guard<std::mutex> lock(g_mutex);
  if (out_old_access) *out_old_access = PageAccess::kNoAccess;
  const uintptr_t a = reinterpret_cast<uintptr_t>(base_address);
  if (!Aligned(a, length)) return false;
  Reservation* r = Find(a, length);
  if (!r) return false;
  const size_t first = (a - r->base) / kPage, count = length / kPage;
  if (out_old_access && r->pages[first]) *out_old_access = static_cast<PageAccess>(r->pages[first] - 1);
  for (size_t i = 0; i < count; ++i) {
    if (!r->pages[first + i]) return false;  // VirtualProtect fails on uncommitted pages
  }
  // Recorded, not enforced by the MMU (see the header); pages committed with kNoAccess get their backing now.
  if (!kLazyCommit && access != PageAccess::kNoAccess && !Back(*r, first, count)) return false;  // lazy: on touch
  std::memset(&r->pages[first], 1 + static_cast<int>(access), count);
  return true;
}

bool QueryProtect(void* base_address, size_t& length, PageAccess& access_out) {
  std::lock_guard<std::mutex> lock(g_mutex);
  const uintptr_t a = reinterpret_cast<uintptr_t>(base_address) & ~(kPage - 1);
  Reservation* r = Find(a, kPage);
  if (!r) return false;
  const size_t first = (a - r->base) / kPage, total = r->size / kPage;
  const uint8_t v = r->pages[first];
  size_t n = 1;
  while (first + n < total && r->pages[first + n] == v) ++n;
  length = n * kPage;
  access_out = v ? static_cast<PageAccess>(v - 1) : PageAccess::kNoAccess;
  return true;
}

FileMappingHandle CreateFileMappingHandle(const std::filesystem::path&, size_t, PageAccess, bool) {
  return kFileMappingHandleInvalid;
}

void CloseFileMappingHandle(FileMappingHandle, const std::filesystem::path&) {}

void* MapFileView(FileMappingHandle, void*, size_t, PageAccess, size_t) {
  return nullptr;
}

bool UnmapFileView(FileMappingHandle, void*, size_t) {
  return false;
}

void* GetFileMappingBase(FileMappingHandle) {
  return nullptr;
}

}  // namespace rex::memory

// Commit on first touch (see the header). xmemory enables the window and disables its MMIO and guard slots.
extern "C" void RexVitaTouchCommitRange(uintptr_t begin, size_t length, bool on) {
  std::lock_guard<std::mutex> lock(rex::memory::g_mutex);
  rex::memory::g_touch.push_back({begin, begin + length, on});
}

// apply_zero_skip_memset.py: the native memset skips zero fills of whole chunks that have no block yet.
extern "C" size_t RexZeroSkipUnit() {
  return rex::memory::kLazyCommit ? rex::memory::kChunk : 0;
}
extern "C" bool RexZeroSkipUntouched(uintptr_t host) {
  using namespace rex::memory;
  std::lock_guard<std::mutex> lock(g_mutex);
  Reservation* r = Find(host, kChunk);
  return r && r->chunks[(host - r->base) / kChunk] < 0;
}

// From the data abort handler, on the faulting thread: true if the chunk holding `address` was allocated now (the
// access is retried). No logging here (the counters go in the [mem] line).
extern "C" bool RexVitaCommitOnTouch(uintptr_t address) {
  using namespace rex::memory;
  std::lock_guard<std::mutex> lock(g_mutex);
  bool on = false;
  for (const auto& t : g_touch) {
    if (address >= t.begin && address < t.end) on = t.on;
  }
  if (!on) return false;
  Reservation* r = Find(address & ~(kChunk - 1), kChunk);
  if (!r) return false;
  const size_t c = (address - r->base) / kChunk;
  if (r->chunks[c] >= 0) return false;  // backed already: a real fault
  const SceUID uid = AllocChunk(r->base + c * kChunk);
  if (uid < 0) return false;
  r->chunks[c] = uid;
  if (!g_touch_commits++) g_touch_first = address;
  return true;
}

