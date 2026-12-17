#!/usr/bin/env python3
"""Vita (2026-12-17, port/OPTIMIZATIONS.md "C7"): cheaper guest-window translation for every guest access.

The guest window (M2) gives each guest access host = base + addr + rex_guest_window_off[addr >> 24]: per access a
shift, a table load, two adds, and the table is reloaded after every guest store (it is a plain global, and guest
stores are untyped). Profile hw15: drawing is ~75% of the main thread, spread over hundreds of functions; this tax is
on all of them (and on the audio threads).

Three changes, same guest addresses and the same host bytes for every access the window design allows:
  1. A table of host pointers, rex_guest_window_host[g] = virtual_membase + rex_guest_window_off[g] (filled with the
     offsets in xmemory.cpp, never written after): one add less per access and no live `base` register.
  2. The generated code sees it as const, so the compiler keeps a loaded entry across guest stores (they cannot
     change a const object) and shares it between accesses through the same register.
  3. D-form accesses (register + displacement) take the granule of the register, not of register + displacement.
     Every granule of a guest region has the same offset (regions are laid out linearly, M2), so the result differs
     only for an access that starts in one region and lands in another, which the window design already treats as a
     fault (such an address has no slot of its own). Like dform_disp_split ("Mass Effect diet"), reg + disp is not
     wrapped at 2^32 (a guest access to 0xFFFFxxxx+ or a negative offset from a near-null pointer: a fault anyway).

Off switch: -DREX_VITA_WINDOW_EA (the old forms). Idempotent. Usage: apply_vita_window_fast.py [bj3vita tree]
"""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_window_fast.py'


def patch(rel, old, new, count=1):
    p = root / rel
    s = p.read_text()
    if new in s:
        print('already patched', rel)
        return
    n = s.count(old)
    if n != count:
        sys.exit(f'{rel}: expected {count} match(es), found {n}')
    p.write_text(s.replace(old, new))
    print('patched', rel)


# 1. The host-pointer table, filled next to the offsets.
patch('sdk/src/system/xmemory.cpp',
      'extern "C" intptr_t rex_guest_window_off[256] = {};\n',
      'extern "C" intptr_t rex_guest_window_off[256] = {};\n'
      '// bejeweled3-vita (' + MARK + '): virtual_membase + rex_guest_window_off[g], filled with the offsets and never\n'
      '// written after; the generated code reads it as const (port/OPTIMIZATIONS.md C7).\n'
      'extern "C" uintptr_t rex_guest_window_host[256] = {};\n')
# Both layouts end at the same closing of the block that logs the layout: fill the host table there.
patch('sdk/src/system/xmemory.cpp',
      '      REXSYS_INFO("Guest window: physical views A0/C0/E0 translated through the table to the physical base");\n'
      '    }\n',
      '      REXSYS_INFO("Guest window: physical views A0/C0/E0 translated through the table to the physical base");\n'
      '    }\n'
      '    // ' + MARK + ': the host pointer of each granule (C7).\n'
      '    for (uint32_t g = 0; g < 256; ++g)\n'
      '      rex_guest_window_host[g] = uintptr_t(reinterpret_cast<intptr_t>(virtual_membase_) + rex_guest_window_off[g]);\n')

# 2 + 3. The generated code's accessors (pch) and the localized copies' (hot prelude).
PCH = 'app/generated/default/bejeweled3_pch.h'
FAST = '''// bejeweled3-vita (''' + MARK + ''', port/OPTIMIZATIONS.md C7): host = rex_guest_window_host[granule] + addr,
// the table const to this code (filled once at start); D-form accesses take the register's granule.
#if defined(REX_GUEST_WINDOW) && defined(__vita__) && !defined(REX_VITA_WINDOW_EA)
#define REX_VITA_WINDOW_FAST 1
extern "C" const uintptr_t rex_guest_window_host[256];
#define REX_WIN_HOST(a) (reinterpret_cast<uint8_t*>(rex_guest_window_host[(u32)(a) >> 24]) + (u32)(a))
#define REX_WIN_HOST_D(r, d) (reinterpret_cast<uint8_t*>(rex_guest_window_host[(u32)(r) >> 24]) + (u32)(r) + (int32_t)(d))
#endif
'''
p = root / PCH
s = p.read_text()
if MARK in s:
    print('already patched', PCH)
else:
    anchor = '#define REX_LOAD_U8(x) (*(REX_GUEST_VOLATILE u8*)(base + (u32)(x) + REX_PHYS_HOST_OFFSET(x)))\n'
    if s.count(anchor) != 1:
        sys.exit(PCH + ': X-form anchor not found once')
    xform_old = s[s.index(anchor):s.index('#define REX_STORE_U64(x, y)')]
    xform_old = s[s.index(anchor):s.index('\n', s.index('#define REX_STORE_U64(x, y)')) + 1]
    xform_new = '''#if defined(REX_VITA_WINDOW_FAST)
#define REX_LOAD_U8(x) (*(REX_GUEST_VOLATILE u8*)REX_WIN_HOST(x))
#define REX_LOAD_U16(x) __builtin_bswap16(*(REX_GUEST_VOLATILE u16*)REX_WIN_HOST(x))
#define REX_LOAD_U32(x) __builtin_bswap32(*(REX_GUEST_VOLATILE u32*)REX_WIN_HOST(x))
#define REX_LOAD_U64(x) __builtin_bswap64(*(REX_GUEST_VOLATILE u64*)REX_WIN_HOST(x))
#define REX_LOAD_STRING(x, len) std::string_view(reinterpret_cast<const char*>(REX_WIN_HOST(x)), (len))
#define REX_STORE_U8(x, y)  (*(REX_GUEST_VOLATILE u8*)REX_WIN_HOST(x) = (y))
#define REX_STORE_U16(x, y) (*(REX_GUEST_VOLATILE u16*)REX_WIN_HOST(x) = __builtin_bswap16(y))
#define REX_STORE_U32(x, y) (*(REX_GUEST_VOLATILE u32*)REX_WIN_HOST(x) = __builtin_bswap32(y))
#define REX_STORE_U64(x, y) (*(REX_GUEST_VOLATILE u64*)REX_WIN_HOST(x) = __builtin_bswap64(y))
#else
''' + xform_old + '#endif\n'
    s = s.replace(xform_old, FAST + xform_new)
    dold = '#if defined(REX_GUEST_WINDOW) || REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)\n#define REX_LOAD_D_U8(r, d) REX_LOAD_U8((u32)(r) + (d))\n'
    if s.count(dold) != 1:
        sys.exit(PCH + ': D-form anchor not found once')
    dnew = '''#if defined(REX_VITA_WINDOW_FAST)
#define REX_ADDR_D(r, d) REX_WIN_HOST_D(r, d)
#define REX_LOAD_D_U8(r, d) (*(REX_GUEST_VOLATILE u8*)REX_ADDR_D(r, d))
#define REX_LOAD_D_U16(r, d) __builtin_bswap16(*(REX_GUEST_VOLATILE u16*)REX_ADDR_D(r, d))
#define REX_LOAD_D_U32(r, d) __builtin_bswap32(*(REX_GUEST_VOLATILE u32*)REX_ADDR_D(r, d))
#define REX_LOAD_D_U64(r, d) __builtin_bswap64(*(REX_GUEST_VOLATILE u64*)REX_ADDR_D(r, d))
#define REX_STORE_D_U8(r, d, y) (*(REX_GUEST_VOLATILE u8*)REX_ADDR_D(r, d) = (y))
#define REX_STORE_D_U16(r, d, y) (*(REX_GUEST_VOLATILE u16*)REX_ADDR_D(r, d) = __builtin_bswap16(y))
#define REX_STORE_D_U32(r, d, y) (*(REX_GUEST_VOLATILE u32*)REX_ADDR_D(r, d) = __builtin_bswap32(y))
#define REX_STORE_D_U64(r, d, y) (*(REX_GUEST_VOLATILE u64*)REX_ADDR_D(r, d) = __builtin_bswap64(y))
#elif defined(REX_GUEST_WINDOW) || REX_PLATFORM_WIN32 || (REX_PLATFORM_MAC && REX_ARCH_ARM64)
#define REX_LOAD_D_U8(r, d) REX_LOAD_U8((u32)(r) + (d))
'''
    s = s.replace(dold, dnew)
    p.write_text(s)
    print('patched', PCH)

PRE = 'app/src/cpu/bejeweled3_hot_prelude.h'
p = root / PRE
s = p.read_text()
if MARK in s:
    print('already patched', PRE)
else:
    old = s[s.index('#define REX_LOAD_U8(x) (*(u8*)(base'):s.index('\n', s.index('#define REX_STORE_U64(x, y) (*(u64*)(base')) + 1]
    new = '''#if defined(REX_VITA_WINDOW_FAST)  // ''' + MARK + ''' (C7)
#define REX_LOAD_U8(x) (*(u8*)REX_WIN_HOST(x))
#define REX_LOAD_U16(x) __builtin_bswap16(*(u16*)REX_WIN_HOST(x))
#define REX_LOAD_U32(x) __builtin_bswap32(*(u32*)REX_WIN_HOST(x))
#define REX_LOAD_U64(x) __builtin_bswap64(*(u64*)REX_WIN_HOST(x))
#define REX_STORE_U8(x, y) (*(u8*)REX_WIN_HOST(x) = (y))
#define REX_STORE_U16(x, y) (*(u16*)REX_WIN_HOST(x) = __builtin_bswap16(y))
#define REX_STORE_U32(x, y) (*(u32*)REX_WIN_HOST(x) = __builtin_bswap32(y))
#define REX_STORE_U64(x, y) (*(u64*)REX_WIN_HOST(x) = __builtin_bswap64(y))
#else
''' + old + '#endif\n'
    p.write_text(s.replace(old, new))
    print('patched', PRE)

# C7 fix (2026-12-17 ~05:00): 1-byte-aligned access types in the fast macros (see TYPES). Idempotent.
TYPES = '''// Guest accesses may be unaligned (the 360 allows it; ARM str/ldr do too, ldrd/strd/ldm do not): with one lookup
// shared by neighbouring accesses GCC would merge them into ldrd/strd, so the access types are 1-byte aligned (C7 fix,
// 2026-12-17: an strd to a 2-aligned guest address aborted on the console).
typedef uint16_t rex_u16a __attribute__((aligned(1), may_alias));
typedef uint32_t rex_u32a __attribute__((aligned(1), may_alias));
typedef uint64_t rex_u64a __attribute__((aligned(1), may_alias));
'''
def fix_block(s, start, end):
    i = s.index(start); j = s.index(end, i)
    blk = s[i:j]
    for t in ('16', '32', '64'):
        blk = blk.replace(f'u{t}*)REX_', f'rex_u{t}a*)REX_')
    return s[:i] + blk + s[j:]
for rel in (PCH, PRE):
    p = root / rel; s2 = p.read_text()
    if 'rex_u32a' in s2: print('aligned types already in', rel); continue
    if '#define REX_VITA_WINDOW_FAST 1\n' in s2:
        s2 = s2.replace('#define REX_VITA_WINDOW_FAST 1\n', '#define REX_VITA_WINDOW_FAST 1\n' + TYPES, 1)
    if '#if defined(REX_VITA_WINDOW_FAST)\n#define REX_LOAD_U8' in s2:
        s2 = fix_block(s2, '#if defined(REX_VITA_WINDOW_FAST)\n#define REX_LOAD_U8', '#else')
    if 'REX_VITA_WINDOW_FAST)  // ' + MARK + ' (C7)\n#define REX_LOAD_U8' in s2:
        s2 = fix_block(s2, 'REX_VITA_WINDOW_FAST)  // ' + MARK + ' (C7)\n#define REX_LOAD_U8', '#else')
    if '#define REX_ADDR_D(r, d) REX_WIN_HOST_D(r, d)' in s2:
        s2 = fix_block(s2, '#define REX_ADDR_D(r, d) REX_WIN_HOST_D(r, d)', '#elif')
    p.write_text(s2); print('aligned types in', rel)
