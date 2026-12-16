#!/usr/bin/env python3
"""Vita: file reads and writes go through a host bounce buffer, as on the Switch.

The guest window's committed memory is a row of separate 64 KB kernel memory blocks (vita/core/memory_vita.cpp). A
read into guest memory that spans more than one of them never arrives: on hardware the main.rsb index (1,591,296
bytes at offset 2048 into guest 0x40840830, read 2 on the PC) did not show up at all, and the parser then walked 50+
MB of memory nobody had allocated until the Vita ran out (port/OPTIMIZATIONS.md). The Switch port solved the same
kind of refusal with a thread-local host buffer; on the Vita the piece is 256 KB (one per reading thread, from the
newlib heap). Idempotent. Usage: apply_vita_io_bounce.py <tree>
"""
import pathlib
import sys

tree = pathlib.Path(sys.argv[1])
p = tree / 'sdk/src/core/filesystem_posix.cpp'
s = p.read_text()
done = '#if defined(__SWITCH__) || defined(__vita__)  // bejeweled3-vita apply_vita_io_bounce.py'
if done in s:
    print('apply_vita_io_bounce: already applied')
    sys.exit(0)
old_if = '''    handle_ = -1;
  }
#if defined(__SWITCH__)
'''
old_piece = '  static constexpr size_t kPiece = size_t(1) << 20;\n'
new_piece = '''#if defined(__vita__)
  // Vita: guest buffers span several 64 KB kernel blocks, which sceIoPread refuses; 256 KB of newlib heap a thread.
  static constexpr size_t kPiece = size_t(256) << 10;
#else
  static constexpr size_t kPiece = size_t(1) << 20;
#endif
'''
if s.count(old_if) != 1 or s.count(old_piece) != 1:
    sys.exit('apply_vita_io_bounce: anchor not found in ' + str(p))
s = s.replace(old_if, old_if.replace('#if defined(__SWITCH__)\n', done + '\n'))
s = s.replace(old_piece, new_piece)
p.write_text(s)
print('apply_vita_io_bounce: applied')
