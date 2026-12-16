#!/usr/bin/env python3
"""Guest window, phase 2 (port/OPTIMIZATIONS.md M2): a 256-entry table (16 MB granules) and the compact layout.

Needs phase 1 (apply_guest_window.py) applied first. Everything stays behind REX_GUEST_WINDOW.

* The table becomes rex_guest_window_off[256], indexed by addr >> 24, everywhere phase 1 put it.
* --guest_window_compact (Linux, off by default) packs the guest regions into one host range of 46 slots of 16 MB
  (the Vita layout), with no file views: the table does all aliasing (A0/C0/E0 -> physical, 90 -> 80).
    slot 0        v00 granule 0x00 (zero page; Renut's store cards live at the base)
    slot 1        0x7F (GPU/XMA MMIO and writeback; below the physical base, where the MMIO handler looks)
    slots 2..33   physical, linear from physical_membase_: granule 0 at slot 2, 0x0C-0x1F at slots 14-33
                  (slots 3..13 fall in physical 16-192 MB, which is never handed out, and hold:)
    slot 3        v00 0x30 (system threads)       slots 4-5   v40 0x6F-0x70 (title thread stacks)
    slots 6-10    xex 0x80-0x84 (= 0x90-0x94)     slots 11-13 guard (never accessible)
    slots 34..45  v40 0x40-0x4B (game heap, 192 MB)
  Granules outside the window are reserved up front in their heaps, so no allocator ever returns them, and are
  translated to the guard slot. The reservation is 4.5 GB long and the rest of it stays PROT_NONE, so any code that
  still computes base + guest (without the table) faults, and AccessViolationCallback names the guest address.
  The A0/C0/E0 view heaps do no host operations in compact mode: in the file-view layout those land on view
  mappings the game's code never uses, here they would land on physical memory itself.
* Hand-written code that computed base + guest: rex::memory::GuestPtr (the table) in every such site that runs
  with Renut (src/me's native renderer is not patched: it is off), the CRT heap, Renut's PhysicalOf.
Idempotent.
    python3 apply_guest_window2.py [~/bj3vita]
"""
import pathlib, re, sys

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


def sub_all(rel, pattern, repl, expect_min=1):
    p = root / rel
    s = p.read_text()
    s2, n = re.subn(pattern, repl, s)
    if n < expect_min and 'GuestPtr' not in s:
        sys.exit(f'{rel}: {pattern!r} matched {n}')
    p.write_text(s2)
    print(f'patched {rel} ({n})')


# 1. The table: 256 entries, addr >> 24.
for rel in ['sdk/resources/templates/codegen/pch_h.inja', 'app/generated/default/bejeweled3_pch.h',
            'sdk/include/rex/system/xmemory.h', 'app/src/cpu/bejeweled3_hot_common.h',
            'sdk/src/system/xmemory.cpp']:
    p = root / rel
    s = p.read_text()
    s = s.replace('rex_guest_window_off[16]', 'rex_guest_window_off[256]')
    s = s.replace('rex_guest_window_off[(u32)(addr) >> 28]', 'rex_guest_window_off[(u32)(addr) >> 24]')
    s = s.replace('rex_guest_window_off[addr >> 28]', 'rex_guest_window_off[addr >> 24]')
    s = s.replace('rex_guest_window_off[guest_addr >> 28]', 'rex_guest_window_off[guest_addr >> 24]')
    s = s.replace('rex_guest_window_off[guest_address >> 28]', 'rex_guest_window_off[guest_address >> 24]')
    s = s.replace('rex_guest_window_off[a >> 28]', 'rex_guest_window_off[a >> 24]')
    p.write_text(s)
    print('table', rel)

# 1b. The function table (guest code address -> host function) sits in guest memory after the image: indirect calls
# read it through the window too (one table offset: the table is contiguous inside the xex slots).
LOOKUP_OLD = ('#define REX_LOOKUP_FUNC(x, y) \\\n'
              '  (*(PPCFunc**)(x + REX_IMAGE_BASE + REX_IMAGE_SIZE + (u64(u32(y) - REX_CODE_BASE) * 2)))\n')
LOOKUP_NEW = ('#if defined(REX_GUEST_WINDOW)\n'
              '#define REX_LOOKUP_FUNC(x, y)                                                                   \\\n'
              '  (*(PPCFunc**)(x + REX_IMAGE_BASE + REX_IMAGE_SIZE +                                         \\\n'
              '                rex_guest_window_off[u32(REX_IMAGE_BASE + REX_IMAGE_SIZE) >> 24] +            \\\n'
              '                (u64(u32(y) - REX_CODE_BASE) * 2)))\n'
              '#else\n' + LOOKUP_OLD + '#endif\n')
for rel in ['sdk/resources/templates/codegen/_indirect_call.inja', 'app/generated/default/bejeweled3_pch.h']:
    p = root / rel
    s = p.read_text()
    if LOOKUP_NEW not in s:
        if s.count(LOOKUP_OLD) != 1:
            sys.exit(f'{rel}: REX_LOOKUP_FUNC found {s.count(LOOKUP_OLD)} times')
        s = s.replace(LOOKUP_OLD, LOOKUP_NEW)
        p.write_text(s)
    print('lookup', rel)

# 2. xmemory.h: compact-mode globals, const GuestPtr, host-to-guest helper, TranslateRelative, host_ops_.
edit('sdk/include/rex/system/xmemory.h', [
    ('extern "C" intptr_t rex_guest_window_off[256];\n',
     'extern "C" intptr_t rex_guest_window_off[256];\n'
     '// Compact layout (port/OPTIMIZATIONS.md M2 phase 2): host slot (16 MB, from the virtual base) -> guest granule base\n'
     '// (physical slots answer with their A0 view address; UINT32_MAX: unused or guard).\n'
     'extern "C" bool rex_guest_window_compact;\n'
     'extern "C" uint32_t rex_guest_window_slots;\n'
     'extern "C" uint32_t rex_guest_window_rev[64];\n'),
    ('template <typename T = u8*>\ninline T GuestPtr(u8* base, u32 guest_address) noexcept {\n'
     '  return reinterpret_cast<T>(base + guest_address + detail::PhysicalHostOffset(guest_address));\n}\n',
     'template <typename T = u8*>\ninline T GuestPtr(u8* base, u32 guest_address) noexcept {\n'
     '  return reinterpret_cast<T>(base + guest_address + detail::PhysicalHostOffset(guest_address));\n}\n'
     'inline const u8* GuestPtr(const u8* base, u32 guest_address) noexcept {\n'
     '  return base + guest_address + detail::PhysicalHostOffset(guest_address);\n}\n'
     '/// The guest address of a host pointer into the guest window (the inverse of GuestPtr for virtual memory).\n'
     'inline u32 GuestFromHost(const u8* base, const void* host) noexcept {\n'
     '  const uintptr_t o = reinterpret_cast<uintptr_t>(host) - reinterpret_cast<uintptr_t>(base);\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '  if (rex_guest_window_compact && o < (uintptr_t(rex_guest_window_slots) << 24)) {\n'
     '    const u32 r = rex_guest_window_rev[o >> 24];\n'
     '    if (r != UINT32_MAX) return r + u32(o & 0xFFFFFFu);\n'
     '  }\n'
     '#endif\n'
     '  return u32(o);\n}\n'),
    ('  inline T TranslateRelative(size_t relative_address) const {\n'
     '    return reinterpret_cast<T>(membase_ + heap_base_ + host_address_offset_ + relative_address);\n',
     '  inline T TranslateRelative(size_t relative_address) const {\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '    // Heaps addressed from the virtual base go through the window table (which holds E0\'s page too); the\n'
     '    // physical heap (base 0 from the physical base) is linear.\n'
     '    if (heap_type_ != HeapType::kGuestPhysical || heap_base_ != 0) {\n'
     '      const uint32_t guest = heap_base_ + uint32_t(relative_address);\n'
     '      return reinterpret_cast<T>(membase_ + guest + rex_guest_window_off[guest >> 24]);\n'
     '    }\n'
     '#endif\n'
     '    return reinterpret_cast<T>(membase_ + heap_base_ + host_address_offset_ + relative_address);\n'),
    ('  uint32_t host_address_offset() const { return host_address_offset_; }\n',
     '  uint32_t host_address_offset() const { return host_address_offset_; }\n'
     '  // Guest window, compact layout: the A0/C0/E0 view heaps do no host commit/protect (port/OPTIMIZATIONS.md M2).\n'
     '  void set_host_ops(bool on) { host_ops_ = on; }\n'),
    ('  uint32_t host_address_offset_;\n  uint32_t unreserved_page_count_ = 0;\n',
     '  uint32_t host_address_offset_;\n  bool host_ops_ = true;\n  uint32_t unreserved_page_count_ = 0;\n'),
])

# 3. xmemory.cpp
X = 'sdk/src/system/xmemory.cpp'
edit(X, [
    ('extern "C" intptr_t rex_guest_window_off[256] = {};\n',
     'extern "C" intptr_t rex_guest_window_off[256] = {};\n'
     'extern "C" bool rex_guest_window_compact = false;\n'
     'extern "C" uint32_t rex_guest_window_slots = 0;\n'
     'extern "C" uint32_t rex_guest_window_rev[64] = {};\n'
     'REXCVAR_DEFINE_BOOL(guest_window_compact, false, "Memory",\n'
     '                    "Guest window: pack the guest regions into one compact host range (the Vita layout)");\n'
     'namespace {\n'
     'constexpr uint32_t kWinSlots = 46, kWinGuard = 11;\n'
     'constexpr uint64_t kWinSlot = 1ull << 24;\n'
     '// Host slot of a virtual granule (addr >> 24) or of a physical granule; -1: outside the window.\n'
     'int WinVirtualSlot(uint32_t g) {\n'
     '  if (g == 0x00) return 0;\n'
     '  if (g == 0x7F) return 1;\n'
     '  if (g == 0x30) return 3;\n'
     '  if (g == 0x6F || g == 0x70) return int(4 + g - 0x6F);\n'
     '  if (g >= 0x80 && g <= 0x84) return int(6 + g - 0x80);\n'
     '  if (g >= 0x90 && g <= 0x94) return int(6 + g - 0x90);\n'
     '  if (g >= 0x40 && g <= 0x4B) return int(34 + g - 0x40);\n'
     '  return -1;\n'
     '}\n'
     'int WinPhysicalSlot(uint32_t k) { return (k == 0 || (k >= 0x0C && k <= 0x1F)) ? int(2 + k) : -1; }\n'
     'int WinSlotOf(uint32_t g, uint32_t* extra) {\n'
     '  *extra = 0;\n'
     '  if (g < 0xA0) return WinVirtualSlot(g);\n'
     '  const uint32_t view = g & 0xE0u;\n'
     '  const int s = WinPhysicalSlot(g - view);\n'
     '  if (s >= 0 && view == 0xE0) *extra = 0x1000;\n'
     '  return s;\n'
     '}\n'
     'bool WinGuardSlot(uint32_t s) { return s >= kWinGuard && s <= 13; }\n'
     '#if REX_PLATFORM_LINUX\n'
     'uint8_t* MapCompactWindow() {\n'
     '  // 4.5 GB, like the file-view layout: base + guest without the table lands past the slots, in PROT_NONE.\n'
     '  void* r = mmap(nullptr, 0x120000000ull, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);\n'
     '  if (r == MAP_FAILED) return nullptr;\n'
     '  auto* base = static_cast<uint8_t*>(r);\n'
     '  for (uint32_t s = 0; s < kWinSlots; ++s) {\n'
     '    if (WinGuardSlot(s)) continue;\n'
     '    if (mprotect(base + s * kWinSlot, kWinSlot, PROT_READ | PROT_WRITE) != 0) return nullptr;\n'
     '  }\n'
     '  return base;\n'
     '}\n'
     '#endif\n'
     '}  // namespace\n'),
])

p = root / X
s = p.read_text()
s = s.replace('#if REX_PLATFORM_MAC\n#include <sys/mman.h>\n#endif\n',
              '#if REX_PLATFORM_MAC || defined(__linux__)\n#include <sys/mman.h>\n#endif\n'
              '#if defined(__linux__)\n#include <execinfo.h>\n#endif\n', 1)
# The generic (Linux) branch of Initialize: compact mapping instead of the file views.
start_anchor = '#else\n  // Attempt to create our views. This may fail at the first address\n'
end_anchor = '#endif\n  virtual_membase_ = mapping_base_;\n  physical_membase_ = mapping_base_ + 0x100000000ull;\n'
if 'MapCompactWindow();' not in s:
    a = s.index(start_anchor)
    b = s.index(end_anchor, a)
    inner = s[a + len('#else\n'):b]
    s = (s[:a] + '#else\n'
         '#if defined(REX_GUEST_WINDOW) && REX_PLATFORM_LINUX\n'
         '  rex_guest_window_compact = REXCVAR_GET(guest_window_compact);\n'
         '  if (rex_guest_window_compact) {\n'
         '    mapping_base_ = MapCompactWindow();\n'
         '    if (!mapping_base_) {\n'
         '      REXSYS_ERROR("Guest window: unable to reserve the compact host range");\n'
         '      return false;\n'
         '    }\n'
         '  } else\n'
         '#endif\n'
         '  {\n' + inner + '  }\n' + end_anchor +
         '#if defined(REX_GUEST_WINDOW)\n'
         '  if (rex_guest_window_compact) physical_membase_ = mapping_base_ + 2 * kWinSlot;\n'
         '#endif\n' + s[b + len(end_anchor):])
p.write_text(s)

old_fill_re = re.compile(r'    // Phase 1: virtual nibbles in place;.*?REXSYS_INFO\("Guest window: physical views A0/C0/E0 translated through the table to the physical base"\);\n', re.S)
new_fill = (
    '    for (uint32_t s = 0; s < 64; ++s) rex_guest_window_rev[s] = UINT32_MAX;\n'
    '    if (rex_guest_window_compact) {\n'
    '      rex_guest_window_slots = kWinSlots;\n'
    '      for (uint32_t g = 0; g < 256; ++g) {\n'
    '        uint32_t extra;\n'
    '        int s = WinSlotOf(g, &extra);\n'
    '        if (s < 0) s = int(kWinGuard);\n'
    '        rex_guest_window_off[g] = intptr_t(uint64_t(s) * kWinSlot + extra) - intptr_t(uint64_t(g) << 24);\n'
    '        if (s != int(kWinGuard) && (g < 0x90 || g > 0x9F) && g < 0xC0) rex_guest_window_rev[s] = g << 24;\n'
    '      }\n'
    '      REXSYS_INFO("Guest window: compact layout, {} slots of 16 MB at 0x{:X}; base + guest without the table traps",\n'
    '                  kWinSlots, reinterpret_cast<uintptr_t>(virtual_membase_));\n'
    '    } else {\n'
    '      // Phase 1 layout: virtual granules in place; the physical views (A0/C0/E0, E0 one page in) at the\n'
    '      // physical base through the table.\n'
    '      const intptr_t to_phys =\n'
    '          reinterpret_cast<intptr_t>(physical_membase_) - reinterpret_cast<intptr_t>(virtual_membase_);\n'
    '      for (uint32_t g = 0; g < 256; ++g) {\n'
    '        const uint32_t n = g >> 4, view = n & ~1u;\n'
    '        rex_guest_window_off[g] =\n'
    '            n >= 0xA ? to_phys - intptr_t(uint64_t(view) << 28) + (view == 0xE ? 0x1000 : 0) : 0;\n'
    '      }\n'
    '      REXSYS_INFO("Guest window: physical views A0/C0/E0 translated through the table to the physical base");\n'
    '    }\n')
s = p.read_text()
if 'rex_guest_window_slots = kWinSlots;' not in s:
    s, n = old_fill_re.subn(lambda m: new_fill, s)
    if n != 1:
        sys.exit('xmemory.cpp: phase 1 fill not found')
p.write_text(s)

edit(X, [
    ('  // Protect the first and last 64kb of memory.\n',
     '#if defined(REX_GUEST_WINDOW)\n'
     '  if (rex_guest_window_compact) {\n'
     '    // Granules outside the window: reserved (no access) up front, so no allocator hands them out.\n'
     '    const auto mark = [](BaseHeap& heap, bool physical) {\n'
     '      const uint64_t hb = heap.heap_base(), he = hb + heap.heap_size();\n'
     '      for (uint64_t g = hb >> 24; (g << 24) < he; ++g) {\n'
     '        if ((physical ? WinPhysicalSlot(uint32_t(g)) : WinVirtualSlot(uint32_t(g))) >= 0) continue;\n'
     '        const uint64_t start = std::max<uint64_t>(hb, g << 24), end = std::min<uint64_t>(he, (g + 1) << 24);\n'
     '        heap.AllocFixed(uint32_t(start), uint32_t(end - start), heap.page_size(),\n'
     '                        memory::kMemoryAllocationReserve, memory::kMemoryProtectNoAccess);\n'
     '      }\n'
     '    };\n'
     '    mark(heaps_.v00000000, false);\n'
     '    mark(heaps_.v40000000, false);\n'
     '    mark(heaps_.v80000000, false);\n'
     '    mark(heaps_.v90000000, false);\n'
     '    mark(heaps_.physical, true);\n'
     '    heaps_.vA0000000.set_host_ops(false);\n'
     '    heaps_.vC0000000.set_host_ops(false);\n'
     '    heaps_.vE0000000.set_host_ops(false);\n'
     '  }\n'
     '#endif\n'
     '  // Protect the first and last 64kb of memory.\n'),
    ('#else\n  rex::memory::AllocFixed(heaps_.physical.TranslateRelative(0), heaps_.physical.heap_size(),\n',
     '#else\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '  if (!rex_guest_window_compact)  // compact: the physical slots are read-write from the start\n'
     '#endif\n'
     '  rex::memory::AllocFixed(heaps_.physical.TranslateRelative(0), heaps_.physical.heap_size(),\n'),
    ('physical_membase_ + 0x1FFFFFFF, HostToGuestVirtualThunk',
     '\n#if defined(REX_GUEST_WINDOW)\n'
     '      rex_guest_window_compact ? virtual_membase_ + 0x11FFFFFFFull :\n'
     '#endif\n'
     '      physical_membase_ + 0x1FFFFFFF, HostToGuestVirtualThunk'),
    ('    const uintptr_t pb = reinterpret_cast<uintptr_t>(physical_membase_);\n',
     '    const uintptr_t pb = reinterpret_cast<uintptr_t>(physical_membase_);\n'
     '    if (rex_guest_window_compact) {\n'
     '      const uintptr_t o = h - reinterpret_cast<uintptr_t>(virtual_membase_);\n'
     '      const uint32_t r = o < kWinSlots * kWinSlot ? rex_guest_window_rev[o >> 24] : UINT32_MAX;\n'
     '      if (r == UINT32_MAX) return uint32_t(o);\n'
     '      if (r < 0xA0000000u) return r + uint32_t(o & 0xFFFFFFu);\n'
     '      const uint32_t p = (r & 0x1FFFFFFFu) + uint32_t(o & 0xFFFFFFu);\n'
     '      const uint32_t view = g_window_phys_view[p >> 12] ? g_window_phys_view[p >> 12] : 0xAu;\n'
     '      return view == 0xE ? 0xE0000000u + p - 0x1000u : (view << 28) + p;\n'
     '    }\n'),
    ('                                     void* host_address, bool is_write) {\n'
     '  // Access via physical_membase_ is special,',
     '                                     void* host_address, bool is_write) {\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '  if (rex_guest_window_compact) {\n'
     '    const uintptr_t o = reinterpret_cast<uintptr_t>(host_address) - reinterpret_cast<uintptr_t>(virtual_membase_);\n'
     '    if (o >= kWinSlots * kWinSlot && o < 0x120000000ull) {\n'
     '      REXSYS_ERROR("Guest window trap: {} at base + 0x{:09X}, a guest address used without the window table",\n'
     '                   is_write ? "write" : "read", uint64_t(o));\n'
     '#if defined(__linux__)\n'
     '      void* frames[32];  // the code that did it: resolve with addr2line -e <module> <offset>\n'
     '      backtrace_symbols_fd(frames, backtrace(frames, 32), 2);\n'
     '#endif\n'
     '      std::abort();  // one report, not millions (a test of the compact layout)\n'
     '    }\n'
     '    if (o < kWinSlots * kWinSlot && WinGuardSlot(uint32_t(o >> 24))) {\n'
     '      REXSYS_ERROR("Guest window guard: {} of a granule outside the window (host slot {})",\n'
     '                   is_write ? "write" : "read", uint32_t(o >> 24));\n'
     '      return false;\n'
     '    }\n'
     '  }\n'
     '#endif\n'
     '  // Access via physical_membase_ is special,'),
    # Heap host page runs: translated per run, split at 16 MB granules.
    ('  uint8_t* const heap_host_base = membase_ + heap_base_;\n', ''),
    ('    uint8_t* const run_pointer = heap_host_base + size_t(run_first_page) * host_page_size;\n',
     '    uint8_t* const run_pointer =\n'
     '        TranslateRelative<uint8_t*>(size_t(run_first_page) * host_page_size - host_address_offset_);\n'),
    ('    if (access == run_access) {\n      continue;\n    }\n    if (!flush_run(host_page - 1)) {',
     '    if (access == run_access && ((uint64_t(host_page) * host_page_size) & 0xFFFFFFu) != 0) {\n'
     '      continue;  // a run never crosses a 16 MB granule (the guest window places granules apart)\n'
     '    }\n    if (!flush_run(host_page - 1)) {'),
    ('      uint8_t* host_page_pointer = membase_ + heap_base_ + size_t(host_page) * host_page_size;\n',
     '      uint8_t* host_page_pointer =\n'
     '          TranslateRelative<uint8_t*>(size_t(host_page) * host_page_size - host_address_offset_);\n'),
    ('BaseHeap::BaseHeap() : membase_(nullptr)',
     '// Host operations of a heap; off for the view heaps in the compact guest window (see set_host_ops).\n'
     'namespace {\n'
     'inline void* HeapHostAllocFixed(bool on, void* p, size_t n, rex::memory::AllocationType t,\n'
     '                                rex::memory::PageAccess a) {\n'
     '  return on ? rex::memory::AllocFixed(p, n, t, a) : p;\n'
     '}\n'
     'inline bool HeapHostDeallocFixed(bool on, void* p, size_t n, rex::memory::DeallocationType t) {\n'
     '  return on ? rex::memory::DeallocFixed(p, n, t) : true;\n'
     '}\n'
     'inline bool HeapHostProtect(bool on, void* p, size_t n, rex::memory::PageAccess a,\n'
     '                            rex::memory::PageAccess* old = nullptr) {\n'
     '  if (!on) {\n'
     '    if (old) *old = rex::memory::PageAccess::kReadWrite;\n'
     '    return true;\n'
     '  }\n'
     '  return rex::memory::Protect(p, n, a, old);\n'
     '}\n'
     '}  // namespace\n\n'
     'BaseHeap::BaseHeap() : membase_(nullptr)'),
])
s = p.read_text()
i = s.index('BaseHeap::BaseHeap() : membase_(nullptr)')
tail = s[i:]
tail = tail.replace('rex::memory::AllocFixed(', 'HeapHostAllocFixed(host_ops_, ')
tail = tail.replace('rex::memory::DeallocFixed(', 'HeapHostDeallocFixed(host_ops_, ')
tail = tail.replace('rex::memory::Protect(', 'HeapHostProtect(host_ops_, ')
p.write_text(s[:i] + tail)
print('patched', X, '(heap host ops)')

# 4. Hand-written base + guest sites.
G = '::rex::memory::GuestPtr'
HOST_FN = re.compile(r'#if REX_PLATFORM_WIN32 \|\| \(REX_PLATFORM_MAC && REX_ARCH_ARM64\)\n'
                     r'  return base \+ (\w+) \+ \(\1 >= 0xE0000000u \? 0x1000u : 0u\);[^\n]*\n#else\n'
                     r'  return base \+ \1;\n#endif\n')
for rel in ['app/src/bejeweled3_texdiag.cpp', 'app/src/bejeweled3_texture_writes.cpp',
            'app/src/me/bejeweled3_api_internal.h']:
    sub_all(rel, HOST_FN, lambda m: f'  return {G}(base, {m.group(1)});  // the window table\n')

RAW = r'\bbase \+ ([A-Za-z_][\w.]*(?:\[\w+\])?)'
for rel in ['app/src/bejeweled3_throw_log.cpp', 'app/src/bejeweled3_enhancements.cpp',
            'app/src/bejeweled3_quest_menu.cpp', 'app/src/bejeweled3_touch.cpp',
            'app/src/bejeweled3_frame_hooks.cpp', 'app/src/bejeweled3_wmv_ffmpeg.cpp',
            'app/src/bejeweled3_texdiag.cpp', 'app/src/me/bejeweled3_me_hooks.cpp',
            'app/src/renut_engine/gpu/d3d/hooks/shader.cpp', 'sdk/include/rex/system/xfile.h',
            'sdk/include/rex/ppc/stack.h']:
    sub_all(rel, RAW, lambda m: f'{G}(base, {m.group(1)})')

# base[a + b] (a guest address plus a byte offset) -> GuestPtr(base, a)[b]
IDX = r'\bbase\[(\w+) \+ ([^\]]+)\]'
for rel in ['app/src/bejeweled3_throw_log.cpp', 'app/src/bejeweled3_touch.cpp', 'app/src/bejeweled3_wmv_ffmpeg.cpp',
            'app/src/me/bejeweled3_me_hooks.cpp']:
    p = root / rel
    s = p.read_text()
    s2, n = re.subn(IDX, lambda m: f'{G}(base, {m.group(1)})[{m.group(2)}]', s)
    p.write_text(s2)
    print(f'indexed {rel} ({n})')

for rel in ['app/src/bejeweled3_throw_log.cpp', 'app/src/bejeweled3_enhancements.cpp',
            'app/src/bejeweled3_quest_menu.cpp', 'app/src/bejeweled3_touch.cpp',
            'app/src/bejeweled3_frame_hooks.cpp', 'app/src/bejeweled3_wmv_ffmpeg.cpp',
            'app/src/bejeweled3_texdiag.cpp', 'app/src/bejeweled3_texture_writes.cpp',
            'app/src/me/bejeweled3_me_hooks.cpp', 'app/src/renut_engine/gpu/d3d/hooks/shader.cpp',
            'app/src/me/bejeweled3_api_internal.h']:
    p = root / rel
    s = p.read_text()
    if '#include <rex/system/xmemory.h>' not in s:
        s = s.replace('#include', '#include <rex/system/xmemory.h>\n#include', 1)
        p.write_text(s)
for rel in ['sdk/include/rex/system/xfile.h', 'sdk/include/rex/ppc/stack.h']:
    p = root / rel
    s = p.read_text()
    if 'rex/system/xmemory.h' not in s and '"xmemory.h"' not in s:
        s = s.replace('#include', '#include <rex/system/xmemory.h>\n#include', 1)
        p.write_text(s)

edit('sdk/src/kernel/crt/heap.cpp', [
    ('  return membase_ + guest_addr;\n',
     '  return ::rex::memory::GuestPtr(membase_, guest_addr);  // the window table\n'),
    ('  return static_cast<uint32_t>(static_cast<uint8_t*>(host_ptr) - membase_);\n',
     '  return ::rex::memory::GuestFromHost(membase_, host_ptr);\n'),
])

edit('app/src/renut_engine/gpu/render/draw.cpp', [
    ('u32 PhysicalOf(const u8 *data) {\n',
     'u32 PhysicalOf(const u8 *data) {\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '  if (rex_guest_window_compact) {  // port/OPTIMIZATIONS.md M2: host slots, not base + guest\n'
     '    const uint64_t o = uint64_t(uintptr_t(data) - uintptr_t(StoreCards()));\n'
     '    if (o >= (uint64_t(rex_guest_window_slots) << 24))\n'
     '      return UINT32_MAX;\n'
     '    const u32 r = rex_guest_window_rev[o >> 24];\n'
     '    if (r == UINT32_MAX || r < 0xA0000000u)\n'
     '      return UINT32_MAX;\n'
     '    return (r & 0x1FFFFFFFu) + u32(o & 0xFFFFFFu);\n'
     '  }\n'
     '#endif\n'),
])
print('done')
