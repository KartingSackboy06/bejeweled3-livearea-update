#!/usr/bin/env python3
"""NtAllocateVirtualMemory without its memset of fresh commits (2026-12-15, console run 9).

xboxkrnl_memory.cpp zeroes every range NtAllocateVirtualMemory newly commits (Memory::Zero). The PC touch trace
(apply_linux_touch_trace.py) showed that memset as the first touch of 131 MB of the v40 heap: the game's allocator
(sub_822ED5F0) commits its heap up front, so on the Vita, whose lazy commit (memory_vita.cpp) backs a 64 KB chunk only
at its first touch, the memset alone made all of it RAM, and console run 9 ran out at 191 MB physical.
The memset changes nothing where the platform already gives zeros: memory_vita.cpp's Commit zeroes newly committed
pages of a chunk that has a block and allocates new blocks zeroed; Linux decommits with MADV_DONTNEED and fresh
mappings are zero. kernel_commit_zero_skip (default on for the Vita, off elsewhere) skips it. Pages that were already
committed were never zeroed (was_commited), as before.
Idempotent: an edit already present is skipped.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
p = root / 'sdk/src/kernel/xboxkrnl/xboxkrnl_memory.cpp'
s = p.read_text()
old = '''      if (!was_commited) {
        REX_KERNEL_MEMORY()->Zero(address, adjusted_size);
      }'''
new = '''      if (!was_commited && !REXCVAR_GET(kernel_commit_zero_skip)) {  // apply_commit_zero_skip.py
        REX_KERNEL_MEMORY()->Zero(address, adjusted_size);
      }'''
cvar = '''// bejeweled3-vita apply_commit_zero_skip.py: fresh commits already read as zero on these platforms (see the script).
REXCVAR_DEFINE_BOOL(kernel_commit_zero_skip, REX_PLATFORM_VITA != 0, "Kernel",
                    "NtAllocateVirtualMemory: do not memset newly committed memory (the platform gives zeros; on the "
                    "Vita the memset made the whole lazily committed heap RAM)");
'''
if new not in s:
    assert s.count(old) == 1, 'zero anchor'
    s = s.replace(old, new)
if cvar not in s:
    # after the includes: before the first namespace line
    i = s.index('\nnamespace ')
    s = s[:i + 1] + cvar + '\n' + s[i + 1:]
if '#include <rex/cvar.h>' not in s:
    s = s.replace('#include <rex/', '#include <rex/cvar.h>\n#include <rex/', 1)
p.write_text(s)
print('patched', p.relative_to(root))
