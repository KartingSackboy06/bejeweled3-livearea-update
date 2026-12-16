#!/usr/bin/env python3
"""Vita, step 14 (port/OPTIMIZATIONS.md, Vita build): commit on first touch in the compact guest window.

xmemory.cpp, after MapCompactWindow on the Vita: the window is enabled for memory_vita.cpp's RexVitaCommitOnTouch,
except the MMIO slot (1: 0x7F, the MMIO handler needs its faults) and the guard slots (11-13), which keep faulting,
as on the PC where every other slot is read-write from the start. Idempotent: an edit already present is skipped.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
p = root / 'sdk/src/system/xmemory.cpp'
s = p.read_text()
old = '''      REXSYS_ERROR("Guest window: unable to reserve the compact host range");
      return false;
    }
'''
new = old + '''#if REX_PLATFORM_VITA
    {
      // bejeweled3-vita: commit on first touch (memory_vita.cpp; port/patches/apply_vita_touch.py), as the PC's
      // read-write window behaves; the MMIO slot and the guard slots keep faulting.
      const uintptr_t b = reinterpret_cast<uintptr_t>(mapping_base_);
      RexVitaTouchCommitRange(b, size_t(kWinSlots * kWinSlot), true);
      RexVitaTouchCommitRange(b + 1 * kWinSlot, size_t(kWinSlot), false);
      for (uint32_t g = 0; g < kWinSlots; ++g) {
        if (WinGuardSlot(g)) RexVitaTouchCommitRange(b + g * kWinSlot, size_t(kWinSlot), false);
      }
    }
#endif
'''
# An earlier version declared the function inside the block (not valid C++): drop that line if present.
s = s.replace('      extern "C" void RexVitaTouchCommitRange(uintptr_t begin, size_t length, bool on);\n', '')
if new not in s:
    if s.count(old) != 1:
        sys.exit(f'xmemory.cpp: anchor found {s.count(old)} times')
    s = s.replace(old, new)
decl_anchor = '#if REX_PLATFORM_VITA\nuint8_t* MapCompactWindow() {\n'
decl = ('// bejeweled3-vita: memory_vita.cpp, commit on first touch (apply_vita_touch.py).\n'
        'extern "C" void RexVitaTouchCommitRange(uintptr_t begin, size_t length, bool on);\n')
if decl not in s:
    if s.count(decl_anchor) != 1:
        sys.exit(f'xmemory.cpp: MapCompactWindow anchor found {s.count(decl_anchor)} times')
    s = s.replace(decl_anchor, decl + decl_anchor)
p.write_text(s)
print('patched sdk/src/system/xmemory.cpp')
