#!/usr/bin/env python3
"""AUDIO DIAG (2026-12-18, temporary): time the guest XAudio2 / FMOD functions (audio_prof_block.h).
Copies the header to app/generated/hot/bj3_audio_prof.h and opens a BJ3_AUPROF scope at the start of each Native()."""
import os, re, shutil, sys
root = sys.argv[1] if len(sys.argv) > 1 else os.path.expanduser('~/bj3vita')
hot = os.path.join(root, 'app/generated/hot')
here = os.path.dirname(os.path.abspath(__file__))
shutil.copy(os.path.join(here, 'audio_prof_block.h'), os.path.join(hot, 'bj3_audio_prof.h'))
addrs = ['828BD8B8', '82861710', '828B1F30', '828BCD58', '82864330', '828BED70', '8288E068', '828C6158', '828AFB28',
         '82868590', '82860FB8', '8287A2D0', '828A9B78', '828ABCD8']
for slot, a in enumerate(addrs):
    p = os.path.join(hot, f'n_{a}.h')
    s = open(p).read()
    if 'BJ3_AUPROF' in s:
        continue
    s = s.replace('#pragma once\n', '#pragma once\n#include "bj3_audio_prof.h"  // apply_vita_audio_prof.py\n', 1)
    head = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    assert s.count(head) == 1, p
    line = f'  BJ3_AUPROF({slot});  // apply_vita_audio_prof.py\n'
    if a == '82864330':
        line += '  ::bejeweled3::auprof::Meter(ctx, base);  // apply_vita_audio_prof.py\n'
    s = s.replace(head, head + line, 1)
    open(p, 'w').write(s)
fh = os.path.join(root, 'app/src/bejeweled3_frame_hooks.cpp')
s = open(fh).read()
if 'Bj3AuProfReport' not in s:
    s += '\n// AUDIO DIAG (apply_vita_audio_prof.py)\nvoid Bj3AuProfReport(const char* line) { REXLOG_INFO("{}", line); }\n'
    open(fh, 'w').write(s)
print('audio prof: ok')
