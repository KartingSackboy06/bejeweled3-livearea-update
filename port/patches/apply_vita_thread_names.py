#!/usr/bin/env python3
"""Vita: the runtime's thread names reach the per-thread CPU report ([cpu] line, vita_runtime.c).

The kernel names every pthread "pthread" (pthread-embedded gives no name at creation), so the report could not tell
the game's threads apart. set_name / set_current_thread_name (threading_posix.cpp, Vita branches from
apply_vita_platform.py) now also hand the name to RexVitaNameThread; guest threads are named X<start address> and
Renut's render thread renut_render. Run after apply_vita_platform.py. Idempotent.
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
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:80]!r}')
        s = s.replace(old, new)
    if s != orig:
        p.write_text(s)
        print('patched', rel)


edit('sdk/src/core/threading_posix.cpp', [
    ("      vita_name_ = name;  // kept for get_name; the kernel's name was given at creation\n",
     "      vita_name_ = name;  // kept for get_name; the kernel's name was given at creation\n"
     "      RexVitaNameThread(RexSwitchHandleFor(thread_), name.c_str());  // the [cpu] report\n"),
    ("  (void)name;  // the kernel's name was given at creation\n",
     "  RexVitaNameThread(int(RexSwitchCurrentThreadId()), std::string(name).c_str());  // the [cpu] report\n"),
])

# Guest threads: named by their entry (X<start address>, the recompiled sub_<address>) instead of the host id.
edit('sdk/src/system/xthread.cpp', [
    ('    set_name(fmt::format("XThread{:04X}", thread_->system_id()));\n',
     '#if defined(__vita__)\n'
     '    set_name(fmt::format("X{:08X}", creation_params_.start_address));  // the [cpu] report: sub_<address>\n'
     '#else\n'
     '    set_name(fmt::format("XThread{:04X}", thread_->system_id()));\n'
     '#endif\n'),
])

# Renut's render thread (a plain pthread).
edit('app/src/renut_engine/gpu/backend/render_thread.cpp', [
    ('#include <rex/cvar.h>\n', '#include <rex/cvar.h>\n#include <rex/thread.h>\n'),
    ('#if defined(_WIN32)\n  SetThreadDescription(GetCurrentThread(), L"renut render");\n#endif\n',
     '#if defined(_WIN32)\n  SetThreadDescription(GetCurrentThread(), L"renut render");\n#endif\n'
     '#if defined(__vita__)\n  rex::thread::set_current_thread_name("renut_render");  // the [cpu] report\n#endif\n'),
])
