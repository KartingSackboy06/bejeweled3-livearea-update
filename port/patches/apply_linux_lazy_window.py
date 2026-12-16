#!/usr/bin/env python3
"""PC diagnostic (port/OPTIMIZATIONS.md, Vita build): the Linux compact window backed lazily, as on the Vita.

--guest_window_compact_lazy (Linux, with --guest_window_compact): MapCompactWindow leaves every slot PROT_NONE (the
heaps' commits make pages read-write, as memory_vita.cpp's do on the console) instead of making the non-guard slots
read-write up front. A fault in a non-guard slot is then guest memory used without a commit: the first 40 are logged
with the guest address, what the guest's page table says about it and a host backtrace, and the 64 KB around it is
made read-write so the run goes on (the Vita's commit on first touch). Console runs 4-6 (2026-12-15): the resource
index parser sub_82450C38 touched 50+ MB of the v40 heap that was never committed, until the console's memory ran out.
Not compiled for the Vita. Idempotent: an edit already present is skipped.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs):
    p = root / rel
    s = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    p.write_text(s)
    print('patched', rel)


edit('sdk/src/system/xmemory.cpp', [
    ('''#elif REX_PLATFORM_LINUX
uint8_t* MapCompactWindow() {
  // 4.5 GB, like the file-view layout: base + guest without the table lands past the slots, in PROT_NONE.
  void* r = mmap(nullptr, 0x120000000ull, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (r == MAP_FAILED) return nullptr;
  auto* base = static_cast<uint8_t*>(r);
''', '''#elif REX_PLATFORM_LINUX
REXCVAR_DEFINE_BOOL(guest_window_compact_lazy, false, "Memory",
                    "PC diagnostic: the compact window backed only by the heaps' commits, as on the Vita; guest memory "
                    "used without a commit is logged (first 40) and made read-write (port/patches/apply_linux_lazy_window.py)");
uint8_t* MapCompactWindow() {
  // 4.5 GB, like the file-view layout: base + guest without the table lands past the slots, in PROT_NONE.
  void* r = mmap(nullptr, 0x120000000ull, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  if (r == MAP_FAILED) return nullptr;
  auto* base = static_cast<uint8_t*>(r);
  if (REXCVAR_GET(guest_window_compact_lazy)) return base;  // bejeweled3-vita diagnostic: as the Vita's window
'''),
    ('''    if (o < kWinSlots * kWinSlot && WinGuardSlot(uint32_t(o >> 24))) {
      REXSYS_ERROR("Guest window guard: {} of a granule outside the window (host slot {})",
                   is_write ? "write" : "read", uint32_t(o >> 24));
      return false;
    }
''', '''    if (o < kWinSlots * kWinSlot && WinGuardSlot(uint32_t(o >> 24))) {
      REXSYS_ERROR("Guest window guard: {} of a granule outside the window (host slot {})",
                   is_write ? "write" : "read", uint32_t(o >> 24));
      return false;
    }
#if REX_PLATFORM_LINUX && !REX_PLATFORM_VITA
    // bejeweled3-vita diagnostic (apply_linux_lazy_window.py): guest memory used without a commit.
    if (REXCVAR_GET(guest_window_compact_lazy) && o < kWinSlots * kWinSlot && (o >> 24) != 1) {
      static std::atomic<uint32_t> touches{0};
      const uint32_t rev = rex_guest_window_rev[o >> 24];
      const uint32_t guest = rev == UINT32_MAX ? UINT32_MAX : rev + uint32_t(o & 0xFFFFFFu);
      const uint32_t n = touches.fetch_add(1, std::memory_order_relaxed);
      if (n < 40) {
        HeapAllocationInfo info{};
        BaseHeap* heap = guest != UINT32_MAX ? LookupHeap(guest) : nullptr;
        const bool known = heap && heap->QueryRegionInfo(guest, &info);
        REXSYS_ERROR("[lazy] touch #{}: {} host slot {} + 0x{:06X} = guest {:08X}; heap {:08X}: {} state {:X} protect "
                     "{:X}, region {:08X} + {:X}, allocation {:08X} + {:X}",
                     n + 1, is_write ? "write" : "read", uint32_t(o >> 24), uint32_t(o & 0xFFFFFFu), guest,
                     heap ? heap->heap_base() : 0u, known ? "queried" : "no heap", info.state, info.protect,
                     info.base_address, info.region_size, info.allocation_base, info.allocation_size);
        void* frames[24];
        backtrace_symbols_fd(frames, backtrace(frames, 24), 2);
      }
      auto* page = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(host_address) & ~uintptr_t(0xFFFF));
      if (mprotect(page, 0x10000, PROT_READ | PROT_WRITE) == 0) return true;
    }
#endif
'''),
])
print('done')
