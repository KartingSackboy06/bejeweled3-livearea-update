#!/usr/bin/env python3
"""XAudio's per-voice timing on a native clock (2026-12-18). The mixer (sub_82861710 and its voice functions, all in
XAudio's 0x8285-0x828B range) times each voice when its perf flag is set (+28 & 0x20 of the engine): sub_82846D70
stores "now" in microseconds (KeQueryPerformanceCounter x 1e6 / KeQueryPerformanceFrequency, a 64-bit divide) and
the callers subtract pairs into a 16-bit per-voice processing time (+88, copied to +86 for the voice statistics,
sub_828AF4B0). On the Vita each read went through the guest clock (a host timer call, a mutex try-lock, 64-bit
scaling): ~20 % of the busy XAudio thread, which made only ~55 % of the audio frames in Classic.

Here: the same slot gets the process time in microseconds from one sceKernelGetProcessTimeWide, r3 = 0 as before.
Only differences of two reads are used, so the processing times are still real elapsed microseconds. A wall-clock
measurement of audio CPU time is not game logic (it was never deterministic on the console). Idempotent."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_audio_time.py'
h = root / 'generated/hot/n_82846D70.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('audio_time: n_82846D70 Native() not found once')
    s = s.replace(a, a + '#if defined(__vita__)\n'
                  '  { REX_STORE_D_U32(ctx.r3.u32, 0, uint32_t(sceKernelGetProcessTimeWide())); ctx.r3.s64 = 0; return; }'
                  f'  // {MARK}\n#endif\n')
    b = '#pragma once\n'
    if s.count(b) != 1: sys.exit('audio_time: #pragma once not found once')
    s = s.replace(b, b + f'#if defined(__vita__)\nextern "C" unsigned long long sceKernelGetProcessTimeWide(void);  // {MARK}\n#endif\n')
    h.write_text(s); print('audio_time: n_82846D70')
