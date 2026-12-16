#!/usr/bin/env python3
"""The native CRT memset skips zero-filling guest memory that was never touched (2026-12-15, console run 9).

PC touch trace at 4 KB (apply_linux_touch_trace.py, to the board): 147.5 MB of the v40 heap written, 100.8 MB of it
first by the game's allocator sub_822EF0C8, which zero-fills what it gets from NtAllocateVirtualMemory with the CRT
memset (sub_825DEDD0, native n_825F10B0). That memory is fresh: it reads as zero already. On the Vita a chunk with
no block yet (memory_vita.cpp, lazy commit) gets one, zeroed, at its first touch, so a memset of zero over a whole
untouched unit changes nothing the guest can see, and skipping it keeps the unit without RAM until real data goes in.

  RexZeroSkipUnit()            the unit (Vita: 64 KB chunk; Linux: 4 KB, only with --guest_window_touch_trace,
                               whose PROT_NONE pages are the Vita's unbacked chunks); 0 = off
  RexZeroSkipUntouched(host)   the unit starting at host has never been touched (reads as zero on first touch)

Only zero fills of at least one unit look at it; every other memset is the plain host memset as before.
Edits port/vita/core/memory_vita.cpp (copied into the tree by apply_vita_platform.py; this script also writes the
tree's copy), xmemory.cpp (Linux) and the native memset n_825F10B0.h. Idempotent.
"""
import pathlib, shutil, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
port = pathlib.Path(__file__).resolve().parent.parent


def edit(path, pairs):
    s = path.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{path}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    path.write_text(s)
    print('patched', path)


# Vita: a chunk with no block is untouched (committed or not, it reads as zero when first touched).
edit(port / 'vita/core/memory_vita.cpp', [
    ('''// From the data abort handler, on the faulting thread:''',
     '''// apply_zero_skip_memset.py: the native memset skips zero fills of whole chunks that have no block yet.
extern "C" size_t RexZeroSkipUnit() {
  return rex::memory::kLazyCommit ? rex::memory::kChunk : 0;
}
extern "C" bool RexZeroSkipUntouched(uintptr_t host) {
  using namespace rex::memory;
  std::lock_guard<std::mutex> lock(g_mutex);
  Reservation* r = Find(host, kChunk);
  return r && r->chunks[(host - r->base) / kChunk] < 0;
}

// From the data abort handler, on the faulting thread:'''),
])
shutil.copyfile(port / 'vita/core/memory_vita.cpp', root / 'sdk/src/core/memory_vita.cpp')

# Linux, touch trace only: a bitmap of the 4 KB pages the trace mapped.
edit(root / 'sdk/src/system/xmemory.cpp', [
    ('''extern "C" uintptr_t rex_touch_trace_lo, rex_touch_trace_hi;
''', '''extern "C" uintptr_t rex_touch_trace_lo, rex_touch_trace_hi;
std::vector<uint8_t> g_touch_trace_mapped;  // apply_zero_skip_memset.py: 4 KB pages the trace made read-write
'''),
    ('''      rex_touch_trace_hi = rex_touch_trace_lo + size_t(kWinSlots * kWinSlot);
''', '''      rex_touch_trace_hi = rex_touch_trace_lo + size_t(kWinSlots * kWinSlot);
      g_touch_trace_mapped.assign(size_t(kWinSlots * kWinSlot) >> 12, 0);
'''),
    ('''      if (mprotect(page, gran, PROT_READ | PROT_WRITE) == 0) return true;''',
     '''      if (mprotect(page, gran, PROT_READ | PROT_WRITE) == 0) {
        if (!g_touch_trace_mapped.empty()) {  // apply_zero_skip_memset.py
          const uintptr_t k = (reinterpret_cast<uintptr_t>(page) - rex_touch_trace_lo) >> 12;
          for (uintptr_t i = 0; i < (gran >> 12) && k + i < g_touch_trace_mapped.size(); ++i) {
            g_touch_trace_mapped[k + i] = 1;
          }
        }
        return true;
      }'''),
])
x = root / 'sdk/src/system/xmemory.cpp'
s = x.read_text()
tail = '''
#if REX_PLATFORM_LINUX && !REX_PLATFORM_VITA
// apply_zero_skip_memset.py: with the touch trace, a 4 KB page it never mapped is untouched (reads as zero).
extern "C" size_t RexZeroSkipUnit() {
  return rex::memory::g_touch_trace_mapped.empty() ? 0 : 0x1000;
}
extern "C" bool RexZeroSkipUntouched(uintptr_t host) {
  const auto& m = rex::memory::g_touch_trace_mapped;
  using rex::memory::rex_touch_trace_lo, rex::memory::rex_touch_trace_hi;
  if (m.empty() || host < rex_touch_trace_lo || host >= rex_touch_trace_hi) return false;
  return !m[(host - rex_touch_trace_lo) >> 12];
}
#endif
'''
if 'extern "C" size_t RexZeroSkipUnit()' not in s:
    x.write_text(s.rstrip('\n') + '\n' + tail)
    print('patched', x, '(tail)')

edit(root / 'app/src/cpu/hot/n_825F10B0.h', [
    ('''namespace bejeweled3::hot::n_825F10B0 {
''', '''#if defined(__linux__) || defined(__vita__)
// apply_zero_skip_memset.py: memory_vita.cpp (Vita), xmemory.cpp (Linux touch trace).
extern "C" size_t RexZeroSkipUnit();
extern "C" bool RexZeroSkipUntouched(uintptr_t host);
#endif

namespace bejeweled3::hot::n_825F10B0 {
'''),
    ('''  std::memset(Raw(base, dst), int(ctx.r4.u8), n);
  return true;''', '''#if defined(__linux__) || defined(__vita__)
  // A zero fill over whole units nobody touched yet (they read as zero) skips them: on the Vita such a chunk then
  // stays without RAM (apply_zero_skip_memset.py). Same guest-visible bytes.
  if (ctx.r4.u8 == 0) {
    const size_t u = RexZeroSkipUnit();
    if (u && n >= u) {
      uintptr_t a = reinterpret_cast<uintptr_t>(Raw(base, dst));
      const uintptr_t e = a + n;
      while (a < e) {
        const uintptr_t next = (a & ~uintptr_t(u - 1)) + u;
        if ((a & (u - 1)) == 0 && next <= e && RexZeroSkipUntouched(a)) {
          a = next;
          continue;
        }
        const uintptr_t stop = next < e ? next : e;
        std::memset(reinterpret_cast<void*>(a), 0, stop - a);
        a = stop;
      }
      return true;
    }
  }
#endif
  std::memset(Raw(base, dst), int(ctx.r4.u8), n);
  return true;'''),
])
