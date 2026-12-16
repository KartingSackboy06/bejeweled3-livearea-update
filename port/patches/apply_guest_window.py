#!/usr/bin/env python3
"""Guest window, phase 1 (port/OPTIMIZATIONS.md M2): guest-to-host translation through a 16-entry table.

host = base + addr + rex_guest_window_off[addr >> 28], in the generated code (REX_PHYS_HOST_OFFSET), the hand-written
natives (PhysOff), the runtime (Memory::TranslateVirtual, detail::PhysicalHostOffset) and Renut (GuestPtr).
Phase 1 points the physical views (nibbles A-F: the A0, C0 and E0 views, E0 one page in) at the single physical
base through the table, which is how the Vita must alias them (user code cannot map memory twice there); the
virtual nibbles keep offset 0. HostToGuestVirtual of a physical pointer answers with the view the page was
allocated through (recorded per 4 KB page at allocation), so it stays exact.

Everything is behind REX_GUEST_WINDOW (CMake: -DBEJEWELED3_GUEST_WINDOW=ON); the default build is unchanged.
The generated code must be recompiled (the template and the rendered pch are both patched). Idempotent.
    python3 apply_guest_window.py [~/bj3vita]
"""
import pathlib, re, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'REX_GUEST_WINDOW'


def edit(rel, pairs, regex=False):
    p = root / rel
    s = p.read_text()
    for old, new in pairs:
        if regex:
            s2, n = re.subn(old, new, s)
            if n == 0 and new.split('\n')[0] not in s:
                sys.exit(f'{rel}: pattern not found: {old[:70]!r}')
            s = s2
            continue
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:70]!r}')
        s = s.replace(old, new)
    p.write_text(s)
    print('patched', rel)


# 1. Generated code: the template and the already rendered pch.
PCH_OLD = ('#if REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n'
           '#define REX_PHYS_HOST_OFFSET(addr) (((u32)(addr) >= 0xE0000000u) ? 0x1000u : 0u)\n')
PCH_NEW = ('#if defined(REX_GUEST_WINDOW)\n'
           '// Guest window (Vita port, port/OPTIMIZATIONS.md M2): host = base + addr + rex_guest_window_off[addr >> 28].\n'
           'extern "C" intptr_t rex_guest_window_off[16];\n'
           '#define REX_PHYS_HOST_OFFSET(addr) (rex_guest_window_off[(u32)(addr) >> 28])\n'
           '#elif REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n'
           '#define REX_PHYS_HOST_OFFSET(addr) (((u32)(addr) >= 0xE0000000u) ? 0x1000u : 0u)\n')
DFORM_OLD = '#if REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n#define REX_LOAD_D_U8'
DFORM_NEW = ('#if defined(REX_GUEST_WINDOW) || REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n'
             '#define REX_LOAD_D_U8')
for rel in ('sdk/resources/templates/codegen/pch_h.inja', 'app/generated/default/bejeweled3_pch.h'):
    edit(rel, [(PCH_OLD, PCH_NEW), (DFORM_OLD, DFORM_NEW)])

# 2. Runtime header: the constant becomes the table, TranslateVirtual uses it.
edit('sdk/include/rex/system/xmemory.h', [
    ('constexpr u32 PhysicalHostOffset([[maybe_unused]] u32 guest_addr) noexcept {\n',
     '#if defined(REX_GUEST_WINDOW)\n'
     '}  // namespace rex::memory::detail\n'
     'extern "C" intptr_t rex_guest_window_off[16];\n'
     'namespace rex::memory::detail {\n'
     '// Guest window (port/OPTIMIZATIONS.md M2): the same table the recompiled code adds.\n'
     'inline intptr_t PhysicalHostOffset(u32 guest_addr) noexcept { return rex_guest_window_off[guest_addr >> 28]; }\n'
     '#else\n'
     'constexpr u32 PhysicalHostOffset([[maybe_unused]] u32 guest_addr) noexcept {\n'),
    ('  inline T TranslateVirtual(uint32_t guest_address) const {\n'
     '#if REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && defined(__aarch64__))\n',
     '  inline T TranslateVirtual(uint32_t guest_address) const {\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '    return reinterpret_cast<T>(virtual_membase_ + guest_address + rex_guest_window_off[guest_address >> 28]);\n'
     '#elif REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && defined(__aarch64__))\n'),
])
# close the #if around the constexpr original: its body ends at the first "}\n" after "  return 0u;\n#endif\n"
hdr = root / 'sdk/include/rex/system/xmemory.h'
s = hdr.read_text()
if '#endif  // REX_GUEST_WINDOW PhysicalHostOffset' not in s:
    i = s.index('constexpr u32 PhysicalHostOffset(')
    j = s.index('\n}\n', i) + 3
    s = s[:j] + '#endif  // REX_GUEST_WINDOW PhysicalHostOffset\n' + s[j:]
    hdr.write_text(s)

# 3. Runtime: the table, filled at Initialize; the heap agreement check; the view of each physical page.
edit('sdk/src/system/xmemory.cpp', [
    ('bool Memory::Initialize() {\n',
     '#if defined(REX_GUEST_WINDOW)\n'
     '// Guest window (port/OPTIMIZATIONS.md M2): host = virtual_membase + addr + rex_guest_window_off[addr >> 28].\n'
     'extern "C" intptr_t rex_guest_window_off[16] = {};\n'
     '// Which view (0xA, 0xC or 0xE) each 4 KB physical page was allocated through; 0 = none yet (answered as A0).\n'
     'static uint8_t g_window_phys_view[0x20000000u >> 12];\n'
     'static void RecordPhysicalView(uint32_t physical, uint32_t size, uint32_t view) {\n'
     '  for (uint64_t p = physical >> 12, e = (uint64_t(physical) + size + 0xFFF) >> 12; p < e && p < (0x20000000u >> 12); ++p)\n'
     '    g_window_phys_view[p] = uint8_t(view);\n'
     '}\n'
     '#endif\n\n'
     'bool Memory::Initialize() {\n'),
    ('  REXSYS_INFO("Guest memory arena mapped: virtual base 0x{:016X}, physical base 0x{:016X}",\n'
     '              reinterpret_cast<uintptr_t>(virtual_membase_),\n'
     '              reinterpret_cast<uintptr_t>(physical_membase_));\n',
     '  REXSYS_INFO("Guest memory arena mapped: virtual base 0x{:016X}, physical base 0x{:016X}",\n'
     '              reinterpret_cast<uintptr_t>(virtual_membase_),\n'
     '              reinterpret_cast<uintptr_t>(physical_membase_));\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '  {\n'
     '    // Phase 1: virtual nibbles in place; the physical views (A0/C0/E0, E0 one page in) at the physical base.\n'
     '    const intptr_t to_phys =\n'
     '        reinterpret_cast<intptr_t>(physical_membase_) - reinterpret_cast<intptr_t>(virtual_membase_);\n'
     '    for (uint32_t n = 0; n < 16; ++n) {\n'
     '      const uint32_t view = n & ~1u;\n'
     '      rex_guest_window_off[n] =\n'
     '          n >= 0xA ? to_phys - intptr_t(uint64_t(view) << 28) + (view == 0xE ? 0x1000 : 0) : 0;\n'
     '    }\n'
     '    REXSYS_INFO("Guest window: physical views A0/C0/E0 translated through the table to the physical base");\n'
     '  }\n'
     '#endif\n'),
    ('  if (host_address_offset != detail::PhysicalHostOffset(heap_base)) {\n',
     '#if !defined(REX_GUEST_WINDOW)  // the window table, not a per-heap constant, places the views\n'
     '  if (host_address_offset != detail::PhysicalHostOffset(heap_base)) {\n'),
    ('                 host_address_offset, detail::PhysicalHostOffset(heap_base));\n    std::abort();\n  }\n',
     '                 host_address_offset, detail::PhysicalHostOffset(heap_base));\n    std::abort();\n  }\n'
     '#endif\n'),
    ('uint32_t Memory::HostToGuestVirtual(const void* host_address) const {\n',
     'uint32_t Memory::HostToGuestVirtual(const void* host_address) const {\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '  {\n'
     '    const uintptr_t h = reinterpret_cast<uintptr_t>(host_address);\n'
     '    const uintptr_t pb = reinterpret_cast<uintptr_t>(physical_membase_);\n'
     '    if (h >= pb && h - pb < 0x20000000u) {\n'
     '      const uint32_t p = uint32_t(h - pb);\n'
     '      const uint32_t view = g_window_phys_view[p >> 12] ? g_window_phys_view[p >> 12] : 0xAu;\n'
     '      return view == 0xE ? 0xE0000000u + p - 0x1000u : (view << 28) + p;\n'
     '    }\n'
     '  }\n'
     '#endif\n'),
])
# the view of every physical allocation (Alloc, AllocFixed, AllocRange): after the view heap pinned the address
xp = root / 'sdk/src/system/xmemory.cpp'
s = xp.read_text()
if 'RecordPhysicalView(GetPhysicalAddress(address)' not in s:
    pat = re.compile(r'(    REXSYS_ERROR\("PhysicalHeap::Alloc unable to pin physical memory in physical heap"\);\n'
                     r'(?:    // TODO[^\n]*\n)?    return false;\n  \}\n)')
    s, n = pat.subn(r'\1#if defined(REX_GUEST_WINDOW)\n'
                    r'  RecordPhysicalView(GetPhysicalAddress(address), size, heap_base_ >> 28);\n#endif\n', s)
    if n != 3:
        sys.exit(f'xmemory.cpp: expected 3 pin blocks, found {n}')
    xp.write_text(s)

# 4. Hand-written natives.
edit('app/src/cpu/bejeweled3_hot_common.h', [
    ('inline uint32_t PhysOff(uint32_t a) {\n#if REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n',
     'inline intptr_t PhysOff(uint32_t a) {\n'
     '#if defined(REX_GUEST_WINDOW)\n'
     '  return rex_guest_window_off[a >> 28];  // port/OPTIMIZATIONS.md M2\n'
     '#elif REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n'),
    ('namespace bejeweled3::hot {\n',
     '#if defined(REX_GUEST_WINDOW)\nextern "C" intptr_t rex_guest_window_off[16];\n#endif\n\n'
     'namespace bejeweled3::hot {\n'),
])

# 5. Renut's GuestPtr (behind ~600 renderer translations): through TranslateVirtual in window mode.
edit('app/src/renut_engine/gpu/guest/guest_memory.h', [
    ('#if REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && defined(__aarch64__))\n'
     '  return REX_KERNEL_MEMORY()->TranslateVirtual<T *>(guest_address);',
     '#if defined(REX_GUEST_WINDOW) || REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && defined(__aarch64__))\n'
     '  return REX_KERNEL_MEMORY()->TranslateVirtual<T *>(guest_address);'),
])

# 6. CMake option, before the SDK and the generated code are added (directory scope).
edit('app/CMakeLists.txt', [
    ('if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/rexglue.cmake")\n',
     '# Guest window (Vita memory layout, port/OPTIMIZATIONS.md M2): guest-to-host translation through a 16-entry\n'
     '# table in the runtime, the generated code and the natives. Needs a full rebuild when switched.\n'
     'option(BEJEWELED3_GUEST_WINDOW "Translate guest addresses through the guest window table" OFF)\n'
     'if(BEJEWELED3_GUEST_WINDOW)\n'
     '  add_compile_definitions(REX_GUEST_WINDOW=1)\n'
     'endif()\n\n'
     'if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/rexglue.cmake")\n'),
])
print('guest window phase 1 applied')
