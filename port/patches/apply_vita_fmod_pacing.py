#!/usr/bin/env python3
"""FMOD mixer pacing (2026-12-18, C15). The game's FMOD Ex mixer thread (FMOD::Thread loop sub_82848FC8, timer mode)
runs its callback and then always sleeps (sub_82846E30 -> Sleep): 1 ms here (block 256 samples at 48 kHz = 5.33 ms,
/3, truncated). On the Xbox 360 a block's mix took a fraction of a millisecond. On the Vita it takes ~3.4 ms, so
mix + sleep + wake-up latency (~5.1 ms) is barely faster than real time: after any hiccup FMOD stays behind, XAudio2
replays the stale ring blocks (heard as stretched, crackling music).

Here a thread that mixed a block (sub_8288E068, FMOD's per-block mix) since its last sleep skips that sleep, so a late
mixer catches up back to back and only sleeps when nothing was due. Timing only: FMOD decides what to mix as before.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated'
MARK = 'apply_vita_fmod_pacing.py'

# 1) the per-block mix marks the thread.
p = root / 'hot/n_8288E068.h'
s = p.read_text()
if MARK not in s:
    head = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(head) != 1:
        sys.exit('fmod_pacing: n_8288E068.h Native() not found once')
    s = s.replace('#pragma once\n', '#pragma once\nnamespace bejeweled3::fmodpace { void MarkMixed(); }  // ' + MARK + '\n', 1)
    s = s.replace(head, head + '  ::bejeweled3::fmodpace::MarkMixed();  // ' + MARK + '\n', 1)
    p.write_text(s)

# 2) the thread loop's sleep is skipped right after a mix.
for p in sorted((root / 'default').glob('bejeweled3_recomp.*.cpp')):
    s = p.read_text()
    if 'DEFINE_REX_FUNC(sub_82846E30) {' not in s:
        continue
    if MARK not in s:
        a = 'DEFINE_REX_FUNC(sub_82846E30) {\n\tREX_FUNC_PROLOGUE();\n'
        if s.count(a) != 1:
            sys.exit('fmod_pacing: sub_82846E30 prologue not found once')
        s = s.replace(a, a + '\t// ' + MARK + ': no sleep right after a mix (catch up back to back)\n'
                      '\tif (::bejeweled3::fmodpace::Consume()) { ctx.r3.u64 = 0; return; }\n', 1)
        p.write_text(s)
    break
else:
    sys.exit('fmod_pacing: sub_82846E30 not found')

# 3) the flag, visible to the default (recompiled) code through the precompiled header.
p = root / 'default/bejeweled3_pch.h'
s = p.read_text()
if MARK not in s:
    s += ('\n// ' + MARK + '\nnamespace bejeweled3::fmodpace {\nvoid MarkMixed();  // bejeweled3_frame_hooks.cpp\nbool Consume();\n}\n')
    p.write_text(s)
fh = root.parent / 'src/bejeweled3_frame_hooks.cpp'
s = fh.read_text()
if MARK not in s:
    s += ('\n// ' + MARK + ': see that script. Per thread: did it mix a block since its last FMOD thread-loop sleep?\n'
          'namespace bejeweled3::fmodpace {\n'
          'static thread_local bool t_mixed = false;\n'
          'void MarkMixed() { t_mixed = true; }\n'
          'bool Consume() {\n'
          '  if (!t_mixed) return false;\n'
          '  t_mixed = false;\n'
          '  return true;\n'
          '}\n'
          '}  // namespace bejeweled3::fmodpace\n')
    fh.write_text(s)
print('fmod_pacing: ok')
