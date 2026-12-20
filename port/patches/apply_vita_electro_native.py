#!/usr/bin/env python3
"""Native electricity of the time gems, electro_native_block.h (2026-12-19, NATIVE_REWRITE_PLAN.md): hook in hot n_829DA720.h, the bolt loop.
Before apply_vita_hot_split.py. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/hot'
MARK = 'apply_vita_electro_native.py'
src = (pathlib.Path(__file__).parent / 'electro_native_block.h').read_text()
dst = root / 'bj3_electro_native.h'
p = root / 'n_829DA720.h'
s = p.read_text()
if MARK not in s:
    i = s.index('\nloc_829DA9A4:')
    a = '\n\tl_r11.u64 = REX_LOAD_D_U32(r28.u32, 464);\n'
    j = s.index(a, i)
    if j - i > 6000:
        sys.exit('electro: the hook point is not there')
    hook = ('\n\t{ BEJEWELED3_SYNC_OUT(); const bool done = ::bejeweled3::electro::Bolts(ctx, base, r28.u32, r27.u32, r20.u32, r15.s32, '
            f'int32_t(REX_LOAD_U32(l_r1.u32 + 156)), std::bit_cast<float>(uint32_t(REX_LOAD_U32(l_r1.u32 + 148)))); BEJEWELED3_SYNC_IN(); if (done) goto loc_829DB380; }}  // {MARK}')
    s = s[:j] + hook + s[j:]
    k = s.index('namespace bejeweled3::hot::')
    p.write_text(s[:k] + f'#include <bit>\n#include "bj3_electro_native.h"  // {MARK}\n' + s[k:])
    print('electro:', p.name)
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)
    print('electro:', dst.name)
g = root.parent.parent / 'src/bejeweled3_frame_hooks.cpp'
t = g.read_text()
if MARK not in t:
    g.write_text(t.rstrip('\n') + f'''

// {MARK}: report
void Bj3ElectroReport(uint64_t direct, uint64_t game) {{ REXLOG_INFO("[electro] pieces of bolts: {{}} straight into the batch, {{}} the game's way", direct, game); }}
''')
    print('electro:', g.name)
