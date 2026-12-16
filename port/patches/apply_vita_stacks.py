#!/usr/bin/env python3
"""Vita, step 11 (port/OPTIMIZATIONS.md, Vita build): host thread stacks sized for the Vita's memory.

Every guest thread got a 16 MB host stack (xthread.cpp) and every other host thread 4 MB (rex::thread). A Vita thread
stack is committed memory out of ~365 MB for everything: the second Vita3K run (2026-12-15) failed at the third thread
with SCE_KERNEL_ERROR_NO_FREE_PHYSICAL_PAGE ("Failed to create kernel dispatch thread").
Measured (-fstack-usage on bejeweled3_recomp.42.cpp, Vita GCC -O3, 268 functions): host frames median 30 B, p99 400 B,
max 1,248 B; against the same function's guest frame (stwu r1,-N), 211 pairs: median 0.31x, p90 0.67x, p99 1.21x,
worst one 5.6x. A chain of guest frames needs less host stack than guest stack; runtime code under it (kernel calls,
logging, FFmpeg) has no guest frame. On the Vita: a guest thread's host stack is max(1 MB, 2 x its guest stack +
256 KB); other host threads 1 MB. Other platforms keep 16 MB / 4 MB.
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


edit('sdk/include/rex/thread.h', [
    ('  struct CreationParameters {\n    size_t stack_size = 4_MiB;\n',
     '  struct CreationParameters {\n'
     '#if defined(__vita__)\n'
     '    size_t stack_size = 1_MiB;  // bejeweled3-vita: committed memory (port/patches/apply_vita_stacks.py)\n'
     '#else\n'
     '    size_t stack_size = 4_MiB;\n'
     '#endif\n'),
])
VITA = ('#if defined(__vita__)\n'
        '  // bejeweled3-vita: host frames are smaller than guest ones (apply_vita_stacks.py): 2x the guest stack + 256 KB.\n'
        '  params.stack_size = std::max<size_t>(1_MiB, 2 * size_t({src}) + 256_KiB);\n'
        '#else\n')
edit('sdk/src/system/xthread.cpp', [
    ('  rex::thread::Thread::CreationParameters params;\n  params.stack_size = 16_MiB;  // Allocate a big host stack.\n',
     '  rex::thread::Thread::CreationParameters params;\n' + VITA.format(src='creation_params_.stack_size') +
     '  params.stack_size = 16_MiB;  // Allocate a big host stack.\n#endif\n'),
    ('    params.create_suspended = true;  // Not done restoring yet.\n    params.stack_size = 16_MiB;\n',
     '    params.create_suspended = true;  // Not done restoring yet.\n' +
     VITA.replace('  ', '    ', 1).replace('\n  params', '\n    params').format(src='thread->creation_params_.stack_size') +
     '    params.stack_size = 16_MiB;\n#endif\n'),
])
print('done')
