#!/usr/bin/env python3
"""Vita: PowerPC mulhd / mulhdu without __int128 (32-bit ARM GCC has no 128-bit integers).

The code generator emitted the 64x64 -> high 64 product through __int128. Where the compiler has no __int128
(`__SIZEOF_INT128__` undefined: the Vita), the same value is computed exactly from four 32x32 -> 64 products;
the signed form subtracts the usual corrections. Hosts with __int128 keep the original line, so the PC/Linux
reference builds are unchanged. Checked by port/tests/mulh_test.c against __int128: 50,000,225 cases, 0 failures.

Two parts, both idempotent:
* sdk/src/codegen/builders/arithmetic.cpp: build_mulhd / build_mulhdu emit both forms.
* app/generated/default/*.cpp: the lines already generated are rewritten to exactly what the patched generator
  emits, so a codegen rerun is not needed (and only the files that contain them recompile).
    python3 apply_vita_mulh.py [~/bj3vita]
"""
import pathlib, re, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')

HU = ('const uint64_t p0_ = (a_ & 0xFFFFFFFFu) * (b_ & 0xFFFFFFFFu), p1_ = (a_ & 0xFFFFFFFFu) * (b_ >> 32), '
      'p2_ = (a_ >> 32) * (b_ & 0xFFFFFFFFu), p3_ = (a_ >> 32) * (b_ >> 32); '
      'const uint64_t m_ = (p0_ >> 32) + (p1_ & 0xFFFFFFFFu) + (p2_ & 0xFFFFFFFFu); ')
SIGNED_TAIL = ' - (int64_t(a_) < 0 ? b_ : 0) - (int64_t(b_) < 0 ? a_ : 0)'


def portable(d, a, b, signed):
    return ('\t{ const uint64_t a_ = ' + a + '.u64, b_ = ' + b + '.u64; ' + HU + d +
            '.u64 = p3_ + (p1_ >> 32) + (p2_ >> 32) + (m_ >> 32)' + (SIGNED_TAIL if signed else '') + '; }')


def orig(d, a, b, signed):
    if signed:
        return ('\t' + d + '.s64 = static_cast<int64_t>((static_cast<__int128>(static_cast<int64_t>(' + a +
                '.s64)) * static_cast<__int128>(static_cast<int64_t>(' + b + '.s64))) >> 64);')
    return ('\t' + d + '.u64 = static_cast<uint64_t>((static_cast<__uint128_t>(' + a +
            '.u64) * static_cast<__uint128_t>(' + b + '.u64)) >> 64);')


def wrapped(d, a, b, signed):
    return ('#if defined(__SIZEOF_INT128__)\n' + orig(d, a, b, signed) + '\n#else\n' +
            portable(d, a, b, signed) + '\n#endif')


# --- 1. the generator -------------------------------------------------------------------------------------
def fmt_escape(s):
    return s.replace('{', '{{').replace('}', '}}')


def gen_call(signed):
    # orig/portable with fmt placeholders for d, a, b; braces in the C code escaped for fmt.
    P = '\x00'
    text = wrapped(P + 'D', P + 'A', P + 'B', signed)
    text = fmt_escape(text).replace(P + 'D', '{0}').replace(P + 'A', '{1}').replace(P + 'B', '{2}')
    lit = text.replace('\\', '\\\\').replace('"', '\\"').replace('\t', '\\t').replace('\n', '\\n')
    return ('  ctx.println(\n      "' + lit + '",\n'
            '      ctx.r(ctx.insn.operands[0]), ctx.r(ctx.insn.operands[1]), ctx.r(ctx.insn.operands[2]));\n')


src = root / 'sdk/src/codegen/builders/arithmetic.cpp'
s = src.read_text()
if '__SIZEOF_INT128__' not in s:
    for name, signed in (('mulhd', True), ('mulhdu', False)):
        pat = re.compile(r'(bool build_' + name + r'\(BuilderContext& ctx\) \{\n  // [^\n]*\n)  ctx\.println\(.*?\);\n',
                         re.S)
        s, n = pat.subn(lambda m: m.group(1) + '  // Vita: no __int128 on 32-bit ARM (port/patches/apply_vita_mulh.py).\n'
                        + gen_call(signed), s, count=1)
        if n != 1:
            sys.exit(f'{src}: build_{name} not found')
    src.write_text(s)
    print('patched', src.relative_to(root))

# --- 2. code already generated ---------------------------------------------------------------------------
R = r'([A-Za-z_][\w.\[\]]*)'
pats = [
    (re.compile(r'^\t' + R + r'\.s64 = static_cast<int64_t>\(\(static_cast<__int128>\(static_cast<int64_t>\(' + R +
                r'\.s64\)\) \* static_cast<__int128>\(static_cast<int64_t>\(' + R + r'\.s64\)\)\) >> 64\);$', re.M), True),
    (re.compile(r'^\t' + R + r'\.u64 = static_cast<uint64_t>\(\(static_cast<__uint128_t>\(' + R +
                r'\.u64\) \* static_cast<__uint128_t>\(' + R + r'\.u64\)\) >> 64\);$', re.M), False),
]
for f in sorted((root / 'app/generated/default').glob('*.cpp')):
    t = f.read_text()
    if '__int128' not in t:
        continue
    total = 0
    for pat, signed in pats:
        # skip lines already inside our #if (the original line is kept there)
        def sub(m, signed=signed):
            before = t[:m.start()]
            if before.endswith('#if defined(__SIZEOF_INT128__)\n'):
                return m.group(0)
            return wrapped(m.group(1), m.group(2), m.group(3), signed)
        t2, n = pat.subn(sub, t)
        if t2 != t:
            total += n
            t = t2
    if total:
        f.write_text(t)
        print(f'rewrote {f.name}')

# --- 3. the hand-written native of sub_824D8FF8 (FastDivwu: a 64x32 high product) -------------------------------
# (M * n) >> 64 with M = hi * 2^32 + lo: (hi * n + ((lo * n) >> 32)) >> 32, exact, and no overflow: hi * n is at most
# (2^32 - 1)^2 and the carry term below 2^32, so the sum stays below 2^64. Hosts with __int128 keep the original line.
OLD_DIV = ('    return uint32_t((static_cast<unsigned __int128>(h_824D8FF8_detail::kReciprocals.m[d]) * n) >> 64);\n')
NEW_DIV = ('#if defined(__SIZEOF_INT128__)\n' + OLD_DIV +
           '#else  // Vita: no __int128 on 32-bit ARM (port/patches/apply_vita_mulh.py); the same value, exactly\n'
           '    const uint64_t m = h_824D8FF8_detail::kReciprocals.m[d];\n'
           '    return uint32_t(((m >> 32) * n + (((m & 0xFFFFFFFFu) * n) >> 32)) >> 32);\n'
           '#endif\n')
for rel in ('app/src/cpu/hot/h_824D8FF8.h', 'tools/hand_native_824D8FF8.py'):
    p = root / rel
    t = p.read_text()
    if NEW_DIV in t:
        continue
    if t.count(OLD_DIV) != 1:
        sys.exit(f'{rel}: FastDivwu line found {t.count(OLD_DIV)} times')
    p.write_text(t.replace(OLD_DIV, NEW_DIV))
    print('patched', rel)
