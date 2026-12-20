#!/usr/bin/env python3
"""Native flame-aura list draw (sub_829E0E60), fxlist_native_block.h (2026-12-18, NATIVE_REWRITE_PLAN.md).
The generated hot copy n_829E0E60.h runs bejeweled3::fxl::Draw first; it returns false (the recompiled body runs)
when ux0:data/bejeweled3/nofxl.txt or noblit.txt exists. Runs after apply_vita_fx_thin.py (uses its bj3fxthin
helpers) and apply_vita_blit_native.py. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fxlist_native.py'
here = pathlib.Path(__file__).parent
h = root / 'generated/hot/n_829E0E60.h'
s = h.read_text()
thin_end = '}  // namespace bj3fxthin\n'
if s.count(thin_end) != 1: sys.exit('fxlist_native: run apply_vita_fx_thin.py first')
dst = root / 'generated/hot/bj3_fxlist_native.h'
src = (here / 'fxlist_native_block.h').read_text()
if not dst.exists() or dst.read_text() != src: shutil.copyfile(here / 'fxlist_native_block.h', dst)
if MARK in s: sys.exit(0)
i = s.index('inline void Native(PPCContext& ctx, uint8_t* base) {\n')
a = '\tREX_FUNC_PROLOGUE();\n'
j = s.index(a, i) + len(a)
s = s[:j] + f'\tif (::bejeweled3::fxl::Draw(ctx, base)) return;  // {MARK}\n' + s[j:]
s = s.replace(thin_end, thin_end + f'#include "bj3_fxlist_native.h"  // {MARK}\n', 1)
h.write_text(s)
print('fxlist_native:', h.name)
