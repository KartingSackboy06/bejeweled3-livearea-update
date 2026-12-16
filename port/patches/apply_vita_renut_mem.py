#!/usr/bin/env python3
"""Vita: Renut's draw-capture pool within the host-heap budget.

A returned DrawCapture keeps its storage for the next draw (banjo_renut_capture_pool): the 12.7 KB device snapshot and
the vertex/index vectors at their largest size so far, up to kMaxFree = 2048 free captures (26 MB of snapshots at the
worst). Tracer, 2026-12-16 (bot run): after an effect-heavy frame 145 captures kept ~75 KB of vertices each, 10.9 MB
that stayed. On the Vita the pool keeps at most 256 free captures (Bejeweled 3 draws ~50 a frame) and a returned
capture gives back vertex/index storage above 16 KB (a normal draw's fits; the big ones allocate again, rarely).
Other platforms keep the original code. Idempotent; unchanged files are not rewritten.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs):
    p = root / rel
    s = orig = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    if s != orig:
        p.write_text(s)
        print('patched', rel)


edit('app/src/renut_engine/gpu/backend/queued.cpp', [
    ('      capture->vertices.clear();\n      capture->indices.clear();\n',
     '      capture->vertices.clear();\n      capture->indices.clear();\n'
     '#if defined(__vita__)\n'
     '      // bejeweled3-vita: big vertex/index storage goes back to the heap (port/patches/apply_vita_renut_mem.py).\n'
     '      if (capture->vertices.capacity() > 16384) std::vector<u8>().swap(capture->vertices);\n'
     '      if (capture->indices.capacity() > 16384) std::vector<u8>().swap(capture->indices);\n'
     '#endif\n'),
    ('  static constexpr size_t kMaxFree = 2048;  // more than a frame\'s draws in flight\n',
     '#if defined(__vita__)\n'
     '  static constexpr size_t kMaxFree = 256;  // bejeweled3-vita: ~50 draws a frame; 12.7 KB each (apply_vita_renut_mem.py)\n'
     '#else\n'
     '  static constexpr size_t kMaxFree = 2048;  // more than a frame\'s draws in flight\n'
     '#endif\n'),
])
