#!/usr/bin/env python3
"""Vita, step 13 (port/OPTIMIZATIONS.md, Vita build): the lvsl/lvsr tables 16-byte aligned.

First run on the console (2026-12-15 19:11): an alignment fault (DFSR 0x1) in sub_825F81E0 at
`vld1.64 {d16-d17}, [r3 :64]`: lvsl's simde_mm_load_si128(&VectorShiftTableL[(ea & 0xF) * 16]) is an aligned load,
and on ARMv7 GCC turns it into a NEON load with an alignment hint that faults on an address that is not 8-byte
aligned. The tables (intrinsics.h) were plain uint8_t arrays, aligned to 1; x86 and AArch64 never checked. Now
alignas(16), as the load requires on every platform. Same bytes; nothing the game computes changes.
Idempotent: an edit already present is skipped.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
p = root / 'sdk/include/rex/ppc/intrinsics.h'
s = p.read_text()
for name in ('VectorShiftTableL', 'VectorShiftTableR'):
    old, new = f'inline uint8_t {name}[] = {{', f'alignas(16) inline uint8_t {name}[] = {{'
    if new in s:
        continue
    if s.count(old) != 1:
        sys.exit(f'{p}: {name} found {s.count(old)} times')
    s = s.replace(old, new)
p.write_text(s)
print('patched sdk/include/rex/ppc/intrinsics.h')
