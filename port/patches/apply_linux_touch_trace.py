#!/usr/bin/env python3
"""PC diagnostic (2026-12-15, console run 9): which guest code first touches each 64 KB of committed guest memory.

The Vita backs a committed 64 KB chunk only at its first touch (memory_vita.cpp, lazy commit), and console run 9
still ran out at 191 MB physical: the game touches most of what it commits early. With --guest_window_compact_lazy
and --guest_window_touch_trace (Linux, compact window), commits inside the window leave the pages PROT_NONE, so each
first touch faults into apply_linux_lazy_window.py's handler, which makes the 64 KB read-write (the Vita's chunk) and
writes the guest address and a raw backtrace to touch_trace.txt in the working directory (tools: addr2line).
File reads go through the host bounce buffer on Linux too (a pread into a PROT_NONE page would fail with EFAULT
instead of faulting); the same bytes, one memcpy more.
Not compiled for the Vita. Idempotent: an edit already present is skipped. Needs apply_linux_lazy_window.py.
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


edit('sdk/src/core/memory_posix.cpp', [
    ('''#include <fcntl.h>

#if REX_PLATFORM_MAC''', '''#include <fcntl.h>
// bejeweled3-vita diagnostic (apply_linux_touch_trace.py): commits in [lo, hi) stay PROT_NONE until touched.
extern "C" {
uintptr_t rex_touch_trace_lo = 0, rex_touch_trace_hi = 0;
}

#if REX_PLATFORM_MAC'''),
    ('''  const uint32_t prot_requested = ToPosixProtectFlags(access);
''', '''  const uint32_t prot_requested = ToPosixProtectFlags(access);
#if !REX_PLATFORM_VITA
  if (base_address && allocation_type == AllocationType::kCommit && rex_touch_trace_hi &&
      reinterpret_cast<uintptr_t>(base_address) >= rex_touch_trace_lo &&
      reinterpret_cast<uintptr_t>(base_address) < rex_touch_trace_hi) {
    return base_address;  // apply_linux_touch_trace.py: the first touch faults and is traced
  }
#endif
'''),
])

edit('sdk/src/system/xmemory.cpp', [
    ('''#include <rex/sys_counters.h>
''', '''#include <rex/sys_counters.h>
#if defined(__linux__)
#include <fcntl.h>   // apply_linux_touch_trace.py
#include <unistd.h>
#endif
'''),
    ('''  if (REXCVAR_GET(guest_window_compact_lazy)) return base;  // bejeweled3-vita diagnostic: as the Vita's window
''', '''  if (REXCVAR_GET(guest_window_compact_lazy)) {  // bejeweled3-vita diagnostic: as the Vita's window
    if (REXCVAR_GET(guest_window_touch_trace)) {  // apply_linux_touch_trace.py
      rex_touch_trace_lo = reinterpret_cast<uintptr_t>(base);
      rex_touch_trace_hi = rex_touch_trace_lo + size_t(kWinSlots * kWinSlot);
    }
    return base;
  }
'''),
    ('''uint8_t* MapCompactWindow() {
  // 4.5 GB, like the file-view layout''', '''REXCVAR_DEFINE_BOOL(guest_window_touch_trace, false, "Memory",
                    "PC diagnostic, with guest_window_compact_lazy: commits stay unmapped until touched; each first "
                    "touch of 64 KB goes to touch_trace.txt with a backtrace (port/patches/apply_linux_touch_trace.py)");
extern "C" uintptr_t rex_touch_trace_lo, rex_touch_trace_hi;
uint8_t* MapCompactWindow() {
  // 4.5 GB, like the file-view layout'''),
    ('''      auto* page = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(host_address) & ~uintptr_t(0xFFFF));
      if (mprotect(page, 0x10000, PROT_READ | PROT_WRITE) == 0) return true;''',
     '''      if (REXCVAR_GET(guest_window_touch_trace)) {  // apply_linux_touch_trace.py
        static int fd = open("touch_trace.txt", O_WRONLY | O_CREAT | O_TRUNC | O_APPEND, 0644);
        char line[64];
        const int len = snprintf(line, sizeof(line), "T %08X %c %u\\n", guest, is_write ? 'w' : 'r', n);
        if (fd >= 0 && len > 0) {
          (void)!write(fd, line, size_t(len));
          void* frames[16];
          backtrace_symbols_fd(frames, backtrace(frames, 16), fd);
        }
      }
      // The trace maps 4 KB at a time (how much of each 64 KB chunk is used); the lazy diagnostic alone, 64 KB.
      const uintptr_t gran = REXCVAR_GET(guest_window_touch_trace) ? 0x1000 : 0x10000;
      auto* page = reinterpret_cast<uint8_t*>(reinterpret_cast<uintptr_t>(host_address) & ~(gran - 1));
      if (mprotect(page, gran, PROT_READ | PROT_WRITE) == 0) return true;'''),
])

edit('sdk/src/core/filesystem_posix.cpp', [
    ('#if defined(__SWITCH__) || defined(__vita__)  // bejeweled3-vita apply_vita_io_bounce.py',
     '#if defined(__SWITCH__) || defined(__vita__) || defined(__linux__)  // bejeweled3-vita apply_vita_io_bounce.py, '
     'apply_linux_touch_trace.py'),
])
