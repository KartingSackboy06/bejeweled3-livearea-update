#!/usr/bin/env python3
"""The launch's loader thread (2026-12-19, NATIVE_REWRITE_PLAN.md):
 1. the byte-stream readers and sprite records in native C++ (loader_native_block.h);
 2. the loader thread (entry 8254E888) may use core 0 too, below the main thread's priority (off: noloadcore.txt);
 3. diagnostics: card and copy time in the slow-read lines; unnamed threads are tagged with the code that started them.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
here = pathlib.Path(__file__).parent
MARK = 'apply_vita_loader_native.py'
todo = {}


def text(p):
    return todo[p] if p in todo else p.read_text()


def once(p, old, new):
    s = text(p)
    if s.count(old) != 1:
        sys.exit(f'loader_native: {p.name}: anchor found {s.count(old)} times: {old[:70]!r}')
    todo[p] = s.replace(old, new)


# 1. the natives
todo[root / 'app/generated/hot/bj3_loader_native.h'] = (here / 'loader_native_block.h').read_text()
files = sorted((root / 'app/generated/default').glob('bejeweled3_recomp.*.cpp'))
for fn, native in (('825172D8', 'Read32'), ('82517290', 'Read16'), ('82517568', 'ReadBlock'), ('82424908', 'Construct'),
                   ('82426B28', 'Copy'), ('82427B48', 'Fill')):
    a = f'DEFINE_REX_FUNC(sub_{fn}) {{\n\tREX_FUNC_PROLOGUE();\n'
    hits = [p for p in files if a in text(p)]
    if len(hits) != 1:
        sys.exit(f'loader_native: sub_{fn} found in {len(hits)} files')
    p = hits[0]
    line = f'\tif (bejeweled3::loadnat::{native}(ctx, base)) return;  // {MARK}\n'
    if a + line in text(p):
        continue
    once(p, a, a + line)
    inc = f'#include "../hot/bj3_loader_native.h"  // {MARK}\n'
    if inc not in text(p):
        first, rest = text(p).split('\n', 1)
        if not first.startswith('#include "bejeweled3_funcs'):
            sys.exit(f'loader_native: {p.name}: unexpected first line')
        todo[p] = first + '\n' + inc + rest
p = root / 'app/src/bejeweled3_frame_hooks.cpp'
if MARK not in text(p):
    todo[p] = text(p).rstrip('\n') + f'''

// {MARK}: check mode report (loadnatcheck.txt).
void Bejeweled3LoadNatCheck(int what, bool same) {{
  static const char* const kNames[6] = {{"read32", "read16", "block", "construct", "copy", "fill"}};
  static std::atomic<uint32_t> calls[6], bad[6];
  const uint32_t n = ++calls[what];
  if (!same && ++bad[what] <= 10) REXLOG_INFO("[loadnatcheck] {{}}: MISMATCH at call {{}}", kNames[what], n);
  if (n == 100 || n == 5000 || n % 50000 == 0)
    REXLOG_INFO("[loadnatcheck] {{}}: {{}} calls compared, {{}} differ", kNames[what], n, bad[what].load());
}}
'''
# 2. the loader thread's cores
p = root / 'sdk/src/system/xthread.cpp'
if MARK not in text(p):
    once(p, '    if (guest_thread_ && creation_params_.start_address == 0x82848FC8u) Bj3RegisterFmodThread(sceKernelGetThreadId());\n',
         f'''    // {MARK}: the launch waits for the game's loader thread while the main thread idles: core 0 too, one step
    // below the main thread's priority, so it only gets what the main thread leaves.
    if (guest_thread_ && !main_thread_ && creation_params_.start_address == 0x8254E888u) {{
      FILE* off = std::fopen("ux0:data/bejeweled3/noloadcore.txt", "r");
      if (off) {{
        std::fclose(off);
      }} else {{
        const bool ok = RexSwitchSetCurrentThreadMask(0, 0x7) && RexSwitchSetCurrentThreadPriorityOk(0x2D);
        REXSYS_INFO("[cores] the loader thread may use every core, below the main thread ({{}})", ok ? "ok" : "refused");
      }}
    }}
    if (guest_thread_ && creation_params_.start_address == 0x82848FC8u) Bj3RegisterFmodThread(sceKernelGetThreadId());
''')
# 3. diagnostics
p = root / 'sdk/src/core/filesystem_posix.cpp'
if MARK not in text(p):
    once(p, '#include <cerrno>\n#include <cstdint>\n', '#include <atomic>\n#include <cerrno>\n#include <chrono>\n#include <cstdint>\n')
    once(p, '\nnamespace rex {\n', f'\nstd::atomic<uint32_t> g_bj3_card_us{{0}}, g_bj3_copy_us{{0}};  // since the last read noted (xboxkrnl_io.cpp), {MARK}\n\nnamespace rex {{\n')
    once(p, '      const ssize_t got = pread(handle_, bounce, piece, off_t(file_offset + total));\n',
         '''      const auto t0 = std::chrono::steady_clock::now();
      const ssize_t got = pread(handle_, bounce, piece, off_t(file_offset + total));
      const auto t1 = std::chrono::steady_clock::now();
      g_bj3_card_us += uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(t1 - t0).count());
''')
    once(p, '      std::memcpy(out + total, bounce, size_t(got));\n      total += size_t(got);\n',
         '''      std::memcpy(out + total, bounce, size_t(got));
      g_bj3_copy_us += uint32_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t1).count());
      total += size_t(got);
''')
p = root / 'sdk/src/kernel/xboxkrnl/xboxkrnl_io.cpp'
if MARK not in text(p):
    once(p, '    REXKRNL_WARN("[io] SLOW: read {} bytes of \'{}\' at {} took {:.1f} ms{}", bytes, path,\n                 displacement, us / 1000.0, reread ? " (REREAD)" : "");\n',
         f'''    REXKRNL_WARN("[io] SLOW: read {{}} bytes of '{{}}' at {{}} took {{:.1f}} ms{{}} (card {{:.1f}}, copy {{:.1f}})", bytes, path,
                 displacement, us / 1000.0, reread ? " (REREAD)" : "", card / 1000.0, copy / 1000.0);  // {MARK}
''')
    once(p, '  const int32_t warning_ms = REXCVAR_GET(masseffect_io_warning_ms);\n  if (warning_ms > 0 && us >= static_cast<uint64_t>(warning_ms) * 1000ull &&\n      g_io_warnings.fetch_add(1, std::memory_order_relaxed) < 300) {\n    // The offset is included.',
         '  const uint32_t card = g_bj3_card_us.exchange(0), copy = g_bj3_copy_us.exchange(0);\n'
         '  const int32_t warning_ms = REXCVAR_GET(masseffect_io_warning_ms);\n  if (warning_ms > 0 && us >= static_cast<uint64_t>(warning_ms) * 1000ull &&\n      g_io_warnings.fetch_add(1, std::memory_order_relaxed) < 300) {\n    // The offset is included.')
    s = text(p)
    i = s.index('REXCVAR_DEFINE_INT32(masseffect_io_warning_ms')
    todo[p] = s[:i] + f'extern std::atomic<uint32_t> g_bj3_card_us, g_bj3_copy_us;  // filesystem_posix.cpp, {MARK}\n' + s[i:]
p = root / 'sdk/src/core/vita_runtime.c'
if MARK not in text(p):
    once(p, 'SceUID __wrap_sceKernelCreateThread(const char *name,', f'''/* {MARK}: an unnamed std::thread is tagged with its state's vtable and first member (a function), as
   distances from RexVitaNameThread: "p<vtable>_<member>" (look them up in the ELF). */
void RexVitaNameThread(int uid, const char *name);
static volatile int g_tag_tid;
static char g_tag[24];
int __real_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*start)(void *), void *arg);
int __wrap_pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*start)(void *), void *arg) {{
  const unsigned here = (unsigned)&RexVitaNameThread & ~1u, p = (unsigned)arg;
  const unsigned w0 = p >= 0x81000000u && !(p & 3) ? ((const unsigned *)p)[0] : (unsigned)start;
  const unsigned w1 = p >= 0x81000000u && !(p & 3) ? ((const unsigned *)p)[1] : 0;
  snprintf(g_tag, sizeof(g_tag), "p%X_%X", (w0 - here) & 0xFFFFFFFu, (w1 - here) & 0xFFFFFFFu);
  g_tag_tid = sceKernelGetThreadId();
  const int r = __real_pthread_create(t, a, start, arg);
  g_tag_tid = 0;
  return r;
}}

SceUID __wrap_sceKernelCreateThread(const char *name,''')
    once(p, '      g_thread_name[slot][0] = 0;\n', '''      g_thread_name[slot][0] = 0;
      if (g_tag_tid && g_tag_tid == sceKernelGetThreadId()) memcpy(g_thread_name[slot], g_tag, sizeof(g_tag));
''')
    if '#include <pthread.h>' not in text(p):
        s = text(p)
        i = s.index('#include')
        todo[p] = s[:i] + '#include <pthread.h>\n' + s[i:]
p = root / 'sdk/cmake/rexglue_vita.cmake'
if 'wrap=pthread_create' not in text(p):
    once(p, '--wrap=sceKernelCreateThread', '--wrap=sceKernelCreateThread,--wrap=pthread_create')
for p, s in todo.items():
    if not p.exists() or p.read_text() != s:
        p.write_text(s)
        print('loader_native:', p.name)
