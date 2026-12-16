#!/usr/bin/env python3
"""Vita, step 10 (port/OPTIMIZATIONS.md, Vita build): fctiw / fctid round in the current mode on ARMv7.

The first Vita3K run's instruction-forms self-check (2026-12-15): fctid/fctiw(0.5) gave 1, (2.5) gave 3, (-0.5) -1,
(-2.5) -3 (12 of 248 results wrong). On 32-bit ARM the helpers fell through to simde's portable conversion, which
rounds halves away from zero in every mode; the 360 (and the x86 reference) rounds in the current mode, nearest-even
by default, and the guest's FPSCR.RN is mirrored into the host FPSCR (apply_vita_arm32.py).
ARMv7 (no vrint, no 64-bit convert):
  * fctiw: vcvtr.s32.f64 converts in FPSCR's mode and saturates as the 360 (negative overflow INT32_MIN); values at
    or above INT32_MAX keep the reference's early INT32_MAX.
  * fctid: to an integral double in the current mode by the exact (v + 2^52) - 2^52 (sign-matched; |v| >= 2^52 is
    already integral), then an exact conversion; saturation as the x86 helper (>= 2^63 INT64_MAX, below -2^63
    INT64_MIN).
  asm volatile: the compiler must not move them across a rounding-mode change. Test: port/tests/fcti_arm_test.c
  (qemu-arm, all four modes).
Idempotent: an edit already present is skipped.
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


edit('sdk/include/rex/ppc/diet_ops.h', [
    ('  asm("fcvtzs %x0, %d1" : "=r"(r) : "w"(integral));\n  return r;\n#else\n'
     '  if (v >= 9223372036854775808.0)\n    return INT64_MAX;\n',
     '  asm("fcvtzs %x0, %d1" : "=r"(r) : "w"(integral));\n  return r;\n'
     '#elif defined(__arm__) && defined(__ARM_FP)\n'
     '  // bejeweled3-vita (ARMv7, port/patches/apply_vita_fcti.py): integral in FPSCR\'s mode, then exact.\n'
     '  if (v >= 9223372036854775808.0)\n    return INT64_MAX;\n'
     '  if (v < -9223372036854775808.0)\n    return INT64_MIN;\n'
     '  double integral = v;\n'
     '  if (__builtin_fabs(v) < 4503599627370496.0) {\n'
     '    const double big = v < 0 ? -4503599627370496.0 : 4503599627370496.0;\n'
     '    asm volatile("vadd.f64 %P0, %P1, %P2\\n\\tvsub.f64 %P0, %P0, %P2" : "=&w"(integral) : "w"(v), "w"(big));\n'
     '  }\n'
     '  return int64_t(integral);\n'
     '#else\n'
     '  if (v >= 9223372036854775808.0)\n    return INT64_MAX;\n'),
    ('  asm("fcvtzs %w0, %d1" : "=r"(r) : "w"(integral));\n  return int64_t(r);\n#else\n',
     '  asm("fcvtzs %w0, %d1" : "=r"(r) : "w"(integral));\n  return int64_t(r);\n'
     '#elif defined(__arm__) && defined(__ARM_FP)\n'
     '  // bejeweled3-vita (ARMv7, port/patches/apply_vita_fcti.py): vcvtr rounds in FPSCR\'s mode and saturates.\n'
     '  if (v >= 2147483647.0)\n    return INT32_MAX;\n'
     '  float bits;\n'
     '  asm volatile("vcvtr.s32.f64 %0, %P1" : "=t"(bits) : "w"(v));\n'
     '  int32_t r;\n'
     '  __builtin_memcpy(&r, &bits, sizeof(r));\n'
     '  return int64_t(r);\n'
     '#else\n'),
])
print('done')
