#!/usr/bin/env python3
"""Sound mixer inner loops in NEON (mixer_native_block.h; 2026-12-18, NATIVE_REWRITE_PLAN.md): FMOD voice mix, volume ramp,
low-pass filter and stereo mix, the XAudio gain copy, and the inner loop of the native resampler.
Runs after apply_vita_audio_native.py and before apply_vita_hot_split.py. Off: nomix.txt. Check: mixcheck.txt.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_mixer_native.py'
here = pathlib.Path(__file__).parent
HOOKS = {'828B1F30': 'HookVoiceMix', '828AFB28': 'HookRampMix', '8287A2D0': 'HookLowPass', '828DDDB0': 'HookStereoAdd',
         '828156B0': 'HookGainCopy'}

g = root / 'src/bejeweled3_frame_hooks.cpp'
hooks = g.read_text()
LOOP = '''  const uint8_t* const s = ::rex::memory::GuestPtr(base, src);
  for (uint32_t i = 0; i < n; ++i) {
'''
BLOCK = '// bejeweled3-vita (apply_vita_audio_native.py): native audio hot spots'
todo = {}
if MARK not in hooks:
    if hooks.count(LOOP) != 1 or hooks.count(BLOCK) != 1:
        sys.exit('mixer_native: run apply_vita_audio_native.py first (resampler loop not found once)')
    hooks = hooks.replace(LOOP, f'''  const uint8_t* const s = ::rex::memory::GuestPtr(base, src);
  for (uint32_t i = ::bejeweled3::mixer::ResampleNeon(out, n, s, pos, step, ch, c); i < n; ++i) {{  // {MARK}
''')
    a = '  const uint32_t fmt = ctx.r6.u32, ch = ctx.r9.u32, n = ctx.r4.u32;\n'
    m = '  const int32_t mode = REXCVAR_GET(bejeweled3_audio_native);\n  if (mode <= 0 || g_res_inner) return false;\n' + a
    every = 'if (g_res_calls % 200000 == 0)'
    if hooks.count(m) != 1 or hooks.count(every) != 1:
        sys.exit('mixer_native: Bj3Resample not found once')
    hooks = hooks.replace(m, f'''  int32_t mode = REXCVAR_GET(bejeweled3_audio_native);
  if (mode <= 0 || g_res_inner) return false;
  if (mode == 1 && ::bejeweled3::mixer::CheckOn()) mode = 2;  // {MARK}: mixcheck.txt compares the resampler too
''' + a)
    hooks = hooks.replace(every, 'if (g_res_calls % 20000 == 0)')
    hooks = hooks.replace(BLOCK, f'#include "../generated/hot/bj3_mixer_native.h"  // {MARK}\n' + BLOCK)
    hooks += f'''
// {MARK}: check mode reports (mixcheck.txt)
void Bj3MixReport(const char* what, uint64_t calls, uint64_t bad, float worst) {{
  REXLOG_INFO("[mixcheck] {{}}: {{}} calls, {{}} bad, largest difference {{:.3g}}{{}}", what, calls, bad, worst,
              bad ? " MISMATCH" : "");
}}
'''
    todo[g] = hooks

for addr, fn in HOOKS.items():
    h = root / f'generated/hot/n_{addr}.h'
    s = h.read_text()
    if MARK in s:
        continue
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'mixer_native: {h.name}: Native() not found once')
    j = s.index(a) + len(a)
    line_end = s.index('\n', j) + 1
    if 'BJ3_AUPROF' in s[j:line_end]:  # the audio profiler's mark stays first
        j = line_end
    s = s[:j] + f'  if (::bejeweled3::mixer::{fn}(ctx, base)) return;  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_mixer_native.h"  // {MARK}\n', 1)
    todo[h] = s

# The output callback's reorder loop, in the generated file itself.
for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    s = p.read_text()
    at = s.find('DEFINE_REX_FUNC(sub_82811620) {')
    if at < 0:
        continue
    end = s.find('DEFINE_REX_FUNC(', at + 10)
    body = s[at:end if end > 0 else len(s)]
    if MARK not in body:
        top, last = '\nloc_828116B8:\n', '\tif (!cr0.eq) goto loc_828116B8;\n'
        if body.count(top) != 1 or body.count(last) != 1:
            sys.exit('mixer_native: the loop of sub_82811620 not found once')
        new = body.replace(top, f'\n\tif (::bejeweled3::mixer::Planar(base, REX_LOAD_U32(r31.u32 + 24), r30.u32)) goto bj3_planar_done;  // {MARK}' + top)
        new = new.replace(last, last + 'bj3_planar_done:;\n')
        todo[p] = s[:at] + f'#include "../hot/bj3_mixer_native.h"  // {MARK}\n' + new + s[at + len(body):]
    break
else:
    sys.exit('mixer_native: sub_82811620 not found')

dst = root / 'generated/hot/bj3_mixer_native.h'
if not dst.exists() or dst.read_text() != (here / 'mixer_native_block.h').read_text():
    shutil.copyfile(here / 'mixer_native_block.h', dst)
for p, s in todo.items():
    p.write_text(s)
    print('mixer_native:', p.name)
