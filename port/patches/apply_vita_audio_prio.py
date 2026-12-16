#!/usr/bin/env python3
"""Vita: the audio threads run above the game's threads (stutter and late sounds during heavy effects).

The Switch gives the Audio Worker and the XMA Decoder the audio priority (SwitchPriorityFor in xthread.cpp), above
the guest threads, but that block is REX_PLATFORM_SWITCH only: on the Vita they ran at the default priority, the same
as the busy game threads, so a heavy frame could hold the audio back past the output queue. Here only those two host
threads are raised (REX_SWITCH_PRIO_AUDIO - 4 = default user priority - 5); nothing else changes priority or core.
The Vita defaults (bejeweled3_vita_defaults.toml) also decode XMA on the XMA Decoder thread (audio_xma_in_worker = 1,
as on the Switch) and queue 16 audio frames (85 ms) instead of 8. Idempotent; unchanged files are not rewritten.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
p = root / 'sdk/src/system/xthread.cpp'
s = orig = p.read_text()
old = ('  thread_ = rex::thread::Thread::Create(params, [this]() {\n'
       '    rex::initialize_seh_thread();\n')
new = old + ('#if defined(__vita__)\n'
             '    // bejeweled3-vita (apply_vita_audio_prio.py): the audio threads above the game threads.\n'
             '    if (!guest_thread_ && (std::string_view(thread_name_).starts_with("Audio Worker") ||\n'
             '                           std::string_view(thread_name_).starts_with("XMA Decoder"))) {\n'
             '      RexSwitchSetCurrentThreadPriority(REX_SWITCH_PRIO_AUDIO - 4);\n'
             '    }\n'
             '#endif\n')
inc_old = '#include "../core/threading_switch.h"\n#endif\n'
inc_new = inc_old + '#if defined(__vita__)\n#include <string_view>\n\n#include "../core/threading_vita.h"\n#endif\n'
for o, n in ((inc_old, inc_new), (old, new)):
    if n not in s:
        if s.count(o) != 1:
            sys.exit(f'xthread.cpp: anchor found {s.count(o)} times: {o[:60]!r}')
        s = s.replace(o, n)
if s != orig:
    p.write_text(s)
    print('patched sdk/src/system/xthread.cpp')
