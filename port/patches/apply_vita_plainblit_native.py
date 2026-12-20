#!/usr/bin/env python3
"""Native unrotated image draw (sub_8240D568, sub_8240BBA0, sub_82567320 with the vertex builder sub_82564738),
plainblit_native_block.h (2026-12-18, NATIVE_REWRITE_PLAN.md). Hooks go after REX_FUNC_PROLOGUE, so the text cache's
recorder at the top of n_8240BBA0.h still sees every call. Off when ux0:data/bejeweled3/nopb.txt exists. Runs after
apply_vita_blit_native.py and apply_vita_text_cache.py. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_plainblit_native.py'
here = pathlib.Path(__file__).parent
if not (root / 'generated/hot/bj3_blit_native.h').exists(): sys.exit('plainblit_native: run apply_vita_blit_native.py first')
dst = root / 'generated/hot/bj3_plainblit_native.h'
if not dst.exists() or dst.read_text() != (here / 'plainblit_native_block.h').read_text():
    shutil.copyfile(here / 'plainblit_native_block.h', dst)
for addr, hook in (('8240D568', 'HookDrawCel'), ('8240BBA0', 'HookDrawImage'), ('82567320', 'HookBlt')):
    h = root / f'generated/hot/n_{addr}.h'
    s = h.read_text()
    if MARK in s: continue
    i = s.index('inline void Native(PPCContext& ctx, uint8_t* base) {\n')
    a = '\tREX_FUNC_PROLOGUE();\n'
    j = s.index(a, i) + len(a)
    s = s[:j] + f'\tif (::bejeweled3::plain::{hook}(ctx, base)) return;  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_plainblit_native.h"  // {MARK}\n', 1)
    h.write_text(s); print('plainblit_native:', h.name)
