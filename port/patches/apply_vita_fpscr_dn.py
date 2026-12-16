#!/usr/bin/env python3
"""Vita, step 12 (port/OPTIMIZATIONS.md, Vita build): FPSCR.DN (default NaN) off on the Vita.

The second Vita3K run's self-check (2026-12-15): SingleToDoublePure(7FC00001) gave 7FF8000000000000 where the
reference keeps the payload (7FF8000020000000): every NaN result was the default NaN, i.e. FPSCR bit 25 (DN) on.
The 360 and x86 propagate NaN payloads. The ARMv7 FPSCR block (apply_vita_arm32.py) now clears DN with the exception
enables for every guest thread (FPSCRRegister::InitHost); port/vita/core/vita_runtime.c clears it for the main thread
at start (and logs what it found). Idempotent: an edit already present is skipped.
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


edit('sdk/include/rex/platform/fpscr.h', [
    ('  static inline void setcsr(u32 csr) noexcept { __asm__ __volatile__("vmsr fpscr, %0" : : "r"(csr)); }\n'
     '  static inline void InitHostExceptions(u32& csr) noexcept { csr &= ~ExceptionMask; }\n',
     '  static inline void setcsr(u32 csr) noexcept { __asm__ __volatile__("vmsr fpscr, %0" : : "r"(csr)); }\n'
     '  // bejeweled3-vita: DN (bit 25, default NaN) off too: NaN payloads propagate as on the 360 (apply_vita_fpscr_dn.py).\n'
     '  static constexpr u32 DefaultNaNMask = 1u << 25;\n'
     '  static inline void InitHostExceptions(u32& csr) noexcept { csr &= ~(ExceptionMask | DefaultNaNMask); }\n'),
])
print('done')
