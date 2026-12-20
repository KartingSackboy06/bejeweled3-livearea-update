#!/usr/bin/env python3
"""Native sparks of the star / supernova lightning, sparks_native_block.h (2026-12-19, NATIVE_REWRITE_PLAN.md).
Hooks: the 20-spark loop of sub_82A21BA0 (recompiled code), list 13 in the effects manager's update (hot n_829DC9A0.h)
and drawing (hot n_829DF7D8.h). Runs after apply_vita_blit_native.py. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_sparks_native.py'
here = pathlib.Path(__file__).parent
todo = {}
src = (here / 'sparks_native_block.h').read_text()
dst = root / 'generated/hot/bj3_sparks_native.h'
if not dst.exists() or dst.read_text() != src: todo[dst] = src
def hook(p, anchor, code, include):
    s = p.read_text()
    if MARK in s: return
    if s.count(anchor) != 1: sys.exit(f'sparks_native: {p.name}: {anchor!r} found {s.count(anchor)} times')
    s = s.replace(anchor, anchor + code)
    i = include(s)
    todo[p] = s[:i] + f'#include "{"../hot/" if p.parent.name == "default" else ""}bj3_sparks_native.h"  // {MARK}\n' + s[i:]
first_ns = lambda s: s.index('namespace bejeweled3::hot::')
hot = root / 'generated/hot'
hook(hot / 'n_829DC9A0.h', 'loc_829DCBC4:\n\tBEJEWELED3_LOOP_BARRIER();\n\tREX_LOOP_BARRIER();\n',
     f'\tif (r24.u32 == 13) ::bejeweled3::sparks::Step(base, r27.u32);  // {MARK}\n', first_ns)
hook(hot / 'n_829DF7D8.h', 'loc_829DF9C0:\n\tBEJEWELED3_LOOP_BARRIER();\n\tREX_LOOP_BARRIER();\n\tl_r11.u64 = REX_LOAD_D_U32(l_r1.u32, 100);\n',
     '\tif (l_r11.u32 == 13) { BEJEWELED3_SYNC_OUT(); ::bejeweled3::sparks::Draw(ctx, base, r26.u32, r30.u32, r28.u32); BEJEWELED3_SYNC_IN(); }'
     f'  // {MARK}\n', first_ns)
for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    if 'DEFINE_REX_FUNC(sub_82A21BA0) {' in p.read_text():
        hook(p, 'loc_82A223A8:\n', f'\tif (r29.s32 == 20 && ::bejeweled3::sparks::Burst(ctx, base, r24.u32, r22.s32, r21.s32, r19.s32, r23.s32)) goto loc_82A22618;  // {MARK}\n',
             lambda s: s.index('DEFINE_REX_FUNC('))
        break
else: sys.exit('sparks_native: sub_82A21BA0 not found')
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s.rstrip('\n') + f'''

// {MARK}: report
void Bj3SparksReport(uint64_t made, uint64_t checked, uint64_t bad, uint32_t live, uint64_t direct, uint64_t guest, const char* what, float want, float got) {{
  REXLOG_INFO("[sparks] {{}} made, {{}} live; drawn {{}} straight, {{}} by the game; {{}} compared, {{}} wrong{{}}", made, live, direct, guest, checked, bad,
              what ? fmt::format(": {{}} want {{}} got {{}}", what, want, got) : std::string());
}}
'''
for p, s in todo.items():
    p.write_text(s)
    print('sparks_native:', p.name)
