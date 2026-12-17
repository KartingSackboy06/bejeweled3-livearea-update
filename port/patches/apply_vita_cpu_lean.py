#!/usr/bin/env python3
"""Vita CPU round 1 (2026-12-16, port/OPTIMIZATIONS.md "C1".."C5"): what the hardware profile of 22:10 found.

The game logic ran at 0.5-1 frames a second at stock clocks, every core oversubscribed. Five causes, none of which
changes what the game computes:

C1  The PC self-checks were compiled into the Vita build. The generated pch drops them only for __SWITCH__: every load
    folded to a read-only constant still loaded and compared (RexRoCheck), every flush-mode check the control flow
    proved redundant still tested, every promoted indirect call looked its target up again, and each one added 1 to a
    shared volatile 64-bit counter that all three cores write (about 1.3 million a second on the console, 0 differences
    in 112 million checks and 290 million flush checks). The Vita now takes the Switch's forms.
C2  The runtime census (rex/sys_counters.h) and the export census (rex/hook.h): an out-of-line call or a 64-bit atomic
    add (ldrexd/strexd) on every FPSCR flush write, kernel export call, log call, critical section, wait, Retain and
    Release, plus the PC's critical-section owner cross-check. Reports only: no-ops on the Vita, as on the Switch.
C3  fcfid: the generated code converts int64 to double (`double(x.s64)`, 6,719 sites), a call to libgcc's
    __aeabi_l2d on 32-bit ARM. REX_CVT_I64_F64: a value that fits in 32 bits converts with one vcvt (exact either
    way: every int32 is a double).
C4  fmadd family: std::fma (5,757 sites) is port/vita/rex_fma.c's correctly rounded fma, an out-of-line call that
    moves its doubles to core registers. REX_FMA_EXACT: when both factors are exactly floats (what every fmadds
    reads) the double product is exact (24 + 24 bits <= 53, and the float range keeps it finite and normal), so
    x * y + z rounds once: the definition of fma. Anything else still calls fma.
C5  The core layout (bejeweled3_main_core = 0, already on: "[cores] the guest main thread will take core 0") was a
    no-op off the Switch: the guest main thread now takes core 0 for itself as it starts, the other guest threads
    cores 1-2. On the console the main thread waited for a core 27-29 % of the time, behind the audio threads.

Off switches (compile definitions): REX_VITA_SELF_CHECKS (C1+C2 back), REX_VITA_CVT_FMA_OFF (C3+C4 back).
Idempotent: an edit already present is skipped; the generated-code rewrite matches only the old forms.
"""
import pathlib, re, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs, count=1):
    p = root / rel
    s = p.read_text()
    changed = False
    for old, new in pairs:
        if new in s:
            continue
        n = s.count(old)
        if n != count:
            sys.exit(f'{rel}: anchor found {n} times (want {count}): {old[:90]!r}')
        s = s.replace(old, new)
        changed = True
    if changed:
        p.write_text(s)
        print('patched', rel)


PCH = 'app/generated/default/bejeweled3_pch.h'

# C1: the four read-only-constant / flush-flow gates, then the indirect-call census gate.
edit(PCH, [('#elif defined(__SWITCH__)\n',
            '#elif defined(__SWITCH__) || (defined(__vita__) && !defined(REX_VITA_SELF_CHECKS))\n')], count=4)
edit(PCH, [('#if defined(__SWITCH__) || defined(REX_INDIRECT_CENSUS_OFF)\n',
            '#if defined(__SWITCH__) || defined(REX_INDIRECT_CENSUS_OFF) || '
            '(defined(__vita__) && !defined(REX_VITA_SELF_CHECKS))\n')])

# C3 + C4: the helpers, ahead of the inline-memcall block (before any function body).
edit(PCH, [('// rexglue ports: memcpy / memset of a constant size inline (tools/inline_memcalls.py)\n',
            '// bejeweled3-vita (apply_vita_cpu_lean.py, C3/C4): fcfid and the fmadd family without a library call\n'
            '// where the result is provably the same.\n'
            '#if defined(__vita__) && !defined(REX_VITA_CVT_FMA_OFF)\n'
            '[[gnu::always_inline]] static inline double RexCvtI64F64(int64_t v) noexcept {\n'
            '  const int32_t lo = static_cast<int32_t>(v);\n'
            '  if (static_cast<int64_t>(lo) == v) [[likely]] return static_cast<double>(lo);  // exact: one vcvt\n'
            '  return static_cast<double>(v);\n'
            '}\n'
            '[[gnu::always_inline]] static inline double RexFmaExact(double x, double y, double z) noexcept {\n'
            '  // Both factors exactly floats: the double product is exact, so one rounding of the sum = fma.\n'
            '  if (static_cast<double>(static_cast<float>(x)) == x && static_cast<double>(static_cast<float>(y)) == y)\n'
            '      [[likely]]\n'
            '    return x * y + z;\n'
            '  return std::fma(x, y, z);\n'
            '}\n'
            '#define REX_CVT_I64_F64(v) RexCvtI64F64(v)\n'
            '#define REX_FMA_EXACT(x, y, z) RexFmaExact((x), (y), (z))\n'
            '#else\n'
            '#define REX_CVT_I64_F64(v) double(v)\n'
            '#define REX_FMA_EXACT(x, y, z) std::fma((x), (y), (z))\n'
            '#endif\n'
            '// rexglue ports: memcpy / memset of a constant size inline (tools/inline_memcalls.py)\n')])

# C3 + C4 in the generated code and the localized copies.
cvt = re.compile(r'\bdouble\(([A-Za-z_][A-Za-z_0-9.]*\.s64)\)')
files = sorted((root / 'app/generated/default').glob('bejeweled3_recomp.*.cpp')) + \
    sorted((root / 'app/generated/hot').glob('*.h'))
n_files = n_cvt = n_fma = 0
for p in files:
    s = p.read_text()
    t, a = cvt.subn(r'REX_CVT_I64_F64(\1)', s)
    b = t.count('std::fma(')
    t = t.replace('std::fma(', 'REX_FMA_EXACT(')
    if a or b:
        p.write_text(t)
        n_files += 1
        n_cvt += a
        n_fma += b
print(f'generated code: {n_files} files, {n_cvt} fcfid and {n_fma} fma sites rewritten')

# C2: census no-ops on the Vita.
edit('sdk/include/rex/sys_counters.h', [
    ('#if defined(__SWITCH__)\nextern "C" void RexSwitchPerfAdd(unsigned id, uint64_t value);\n',
     '#if defined(__vita__) && !defined(REX_VITA_SELF_CHECKS)\n'
     '// bejeweled3-vita (apply_vita_cpu_lean.py, C2): the census is a PC report; counts stay (rare, reported).\n'
     '#define REX_SYS_COUNT(id, n) ::rex::syscount::Census((id), static_cast<uint64_t>(n))\n'
     '#define REX_SYS_CENSUS(id, n) ((void)0)\n'
     '#define REX_SYS_CENSUS_SITE(id) ((void)0)\n'
     '#elif defined(__SWITCH__)\nextern "C" void RexSwitchPerfAdd(unsigned id, uint64_t value);\n')])
edit('sdk/include/rex/hook.h', [
    ('#if defined(__SWITCH__)\n#define REX_EXPORT_CENSUS(name) ((void)0)\n',
     '#if defined(__SWITCH__) || (defined(__vita__) && !defined(REX_VITA_SELF_CHECKS))\n'
     '#define REX_EXPORT_CENSUS(name) ((void)0)\n')])
edit('sdk/src/kernel/xboxkrnl/xboxkrnl_rtl.cpp', [
    ('#if !defined(__SWITCH__)\n  // PC self-check: every call compares the id with the looked-up thread\'s.\n',
     '#if !defined(__SWITCH__) && !(defined(__vita__) && !defined(REX_VITA_SELF_CHECKS))\n'
     '  // PC self-check: every call compares the id with the looked-up thread\'s.\n')])

# C5: the core layout on the Vita.
edit('sdk/src/system/xthread.cpp', [
    ('#if REX_PLATFORM_SWITCH\nnamespace {\n// sa2-nx (2026-10-20, RexSetGuestThreadCoreLayout)',
     '#if REX_PLATFORM_SWITCH || defined(__vita__)\nnamespace {\n// sa2-nx (2026-10-20, RexSetGuestThreadCoreLayout)'),
    ('    runtime::ThreadState::Bind(thread_state_.get());\n\n    // Set thread ID override.',
     '#if defined(__vita__)\n'
     '    // bejeweled3-vita (apply_vita_cpu_lean.py, C5): the Switch\'s layout, each guest thread setting its own cores.\n'
     '    if (guest_thread_ && !main_thread_) {\n'
     '      const uint32_t mask = g_guest_core_mask.load(std::memory_order_acquire);\n'
     '      if (mask)\n'
     '        RexSwitchSetCurrentThreadMask(g_guest_core_preferred.load(std::memory_order_relaxed), mask);\n'
     '    }\n'
     '    if (guest_thread_ && main_thread_) {\n'
     '      const int32_t core = g_guest_main_core.load(std::memory_order_acquire);\n'
     '      if (core >= 0) RexSwitchSetCurrentThreadMask(core, uint64_t(1) << core);\n'
     '    }\n'
     '#endif\n'
     '    runtime::ThreadState::Bind(thread_state_.get());\n\n    // Set thread ID override.'),
    ('extern "C" void RexSetGuestThreadCoresAtStart(int main_core, uint32_t others_mask, int others_preferred) {\n'
     '#if REX_PLATFORM_SWITCH\n',
     'extern "C" void RexSetGuestThreadCoresAtStart(int main_core, uint32_t others_mask, int others_preferred) {\n'
     '#if REX_PLATFORM_SWITCH || defined(__vita__)\n')])
