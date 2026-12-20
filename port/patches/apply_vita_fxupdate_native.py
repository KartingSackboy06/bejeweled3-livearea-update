#!/usr/bin/env python3
"""Native effects motion loop (sub_829D8BB8), fxupdate_native_block.h (2026-12-18, NATIVE_REWRITE_PLAN.md).
Off when ux0:data/bejeweled3/nofxu.txt exists. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_fxupdate_native.py'
here = pathlib.Path(__file__).parent
dst = root / 'generated/hot/bj3_fxupdate_native.h'
if not dst.exists() or dst.read_text() != (here / 'fxupdate_native_block.h').read_text():
    shutil.copyfile(here / 'fxupdate_native_block.h', dst)
h = root / 'generated/hot/n_829D8BB8.h'
s = h.read_text()
if MARK not in s:
    i = s.index('inline void Native(PPCContext& ctx, uint8_t* base) {\n')
    a = '\tREX_FUNC_PROLOGUE();\n'
    j = s.index(a, i) + len(a)
    s = s[:j] + f'\tif (::bejeweled3::fxu::Update(ctx, base)) return;  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_fxupdate_native.h"  // {MARK}\n', 1)
    h.write_text(s); print('fxupdate_native:', h.name)
