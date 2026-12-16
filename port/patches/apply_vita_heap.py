#!/usr/bin/env python3
"""Vita, step 15 (port/OPTIMIZATIONS.md, Vita build): Renut's host buffer pools sized for the Vita's heap.

Console run 5 (2026-12-15, large host allocations logged): two 32 MB blocks from operator new at start were the two
upload rings' first chunks (UploadRing::kChunkSize), 64 MB of the 96 MB newlib heap; in milestone 1 plume_gxm keeps
buffers in CPU memory. The draw stream cache's first chunk would take 64 MB more at its first use. Both pools add
chunks as they fill (AddChunk takes max(kChunkSize, need)), so smaller chunks only mean more of them when a frame needs
more. On the Vita: 4 MB each. Other platforms keep 32 / 64 MB. Idempotent: an edit already present is skipped.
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


G = 'app/src/renut_engine/gpu/'
edit(G + 'render/upload_ring.h', [
    ('  static constexpr uint64_t kChunkSize = 32ull << 20;\n',
     '#if defined(__vita__)\n'
     '  static constexpr uint64_t kChunkSize = 4ull << 20;  // bejeweled3-vita: the 96 MB heap (apply_vita_heap.py)\n'
     '#else\n'
     '  static constexpr uint64_t kChunkSize = 32ull << 20;\n'
     '#endif\n'),
])
edit(G + 'render/draw.cpp', [
    ('  static constexpr uint64_t kChunkSize = 64ull << 20;\n  static constexpr uint64_t kAlign = 256;\n',
     '#if defined(__vita__)\n'
     '  static constexpr uint64_t kChunkSize = 4ull << 20;  // bejeweled3-vita: the 96 MB heap (apply_vita_heap.py)\n'
     '#else\n'
     '  static constexpr uint64_t kChunkSize = 64ull << 20;\n'
     '#endif\n'
     '  static constexpr uint64_t kAlign = 256;\n'),
])
print('done')
