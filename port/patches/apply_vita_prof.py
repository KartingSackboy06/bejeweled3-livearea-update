#!/usr/bin/env python3
"""bejeweled3-vita: the on-console guest function profiler's prologue (2026-12-16).

The Vita has no sampling profiler for homebrew, so a profiling build keeps a shadow stack: each guest function's
REX_FUNC_PROLOGUE pushes its name (__PRETTY_FUNCTION__: the localized natives are all "Native", told apart by
their namespace n_82xxxxxx) on its thread's stack and pops it at return; the
sampler in plume_gxm.cpp (bj3_prof_register / ProfSampler) reads the stacks each 2 ms and logs [prof] lines.

Only when app/generated/default/bj3_vita_prof_on.h exists (create it, touch bejeweled3_pch.h, rebuild: every
generated file recompiles; delete it and touch again for a normal build). Without it the prologue is the usual one.

Usage: apply_vita_prof.py <bj3vita tree>   (idempotent)
"""
import pathlib
import sys

MARK = 'bj3_vita_prof_on.h'
BLOCK = r'''// bejeweled3-vita (port/patches/apply_vita_prof.py): the profiling build's prologue, a shadow stack of guest
// function names read by plume_gxm.cpp's sampler. On only when bj3_vita_prof_on.h is next to this file.
#if defined(__vita__) && __has_include("bj3_vita_prof_on.h")
#include <stdint.h>
struct Bj3ProfThread {
  volatile uint32_t depth;
  const char *volatile frames[128];
};
extern thread_local Bj3ProfThread *bj3_prof_tls;
extern "C" Bj3ProfThread *bj3_prof_register(void);
struct Bj3ProfScope {
  Bj3ProfThread *t;
  __attribute__((always_inline)) explicit Bj3ProfScope(const char *f) {
    t = bj3_prof_tls;
    if (__builtin_expect(t == nullptr, 0)) t = bj3_prof_register();
    const uint32_t d = t->depth;
    if (d < 128) t->frames[d] = f;
    t->depth = d + 1;
  }
  __attribute__((always_inline)) ~Bj3ProfScope() { t->depth = t->depth - 1; }
};
#define REX_FUNC_PROLOGUE() Bj3ProfScope ___bj3_prof(__PRETTY_FUNCTION__)
#elif defined(REXGLUE_PROFILE_GUEST_FUNCTIONS) && defined(REXGLUE_ENABLE_PROFILING)'''


def main():
    root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '.')
    p = root / 'app/generated/default/bejeweled3_pch.h'
    s = p.read_text(encoding='utf-8')
    if MARK in s:
        print('apply_vita_prof: already patched')
        return
    anchor = '#if defined(REXGLUE_PROFILE_GUEST_FUNCTIONS) && defined(REXGLUE_ENABLE_PROFILING)'
    assert s.count(anchor) == 1, 'prologue anchor'
    s = s.replace(anchor, BLOCK, 1)
    p.write_text(s, encoding='utf-8')
    print('apply_vita_prof: patched', p)


if __name__ == '__main__':
    main()
