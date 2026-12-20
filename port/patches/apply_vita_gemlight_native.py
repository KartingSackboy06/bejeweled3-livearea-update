#!/usr/bin/env python3
"""Native per-gem light pass (sub_82A28A58), gemlight_native_block.h (2026-12-18, NATIVE_REWRITE_PLAN.md).
n_82A28A58.h runs bejeweled3::gemlight::Draw first; n_82A26FE8.h (the board draw) holds the scope the collected light
list is valid in. Off when ux0:data/bejeweled3/nogl.txt exists. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_gemlight_native.py'
here = pathlib.Path(__file__).parent
dst = root / 'generated/hot/bj3_gemlight_native.h'
if not dst.exists() or dst.read_text() != (here / 'gemlight_native_block.h').read_text():
    shutil.copyfile(here / 'gemlight_native_block.h', dst)
for addr, line in (('82A28A58', 'if (::bejeweled3::gemlight::Draw(ctx, base)) return;'),
                   ('82A26FE8', '::bejeweled3::gemlight::Scope bj3_gemlight_scope;')):
    h = root / f'generated/hot/n_{addr}.h'
    s = h.read_text()
    if MARK in s: continue
    i = s.index('inline void Native(PPCContext& ctx, uint8_t* base) {\n')
    a = '\tREX_FUNC_PROLOGUE();\n'
    j = s.index(a, i) + len(a)
    s = s[:j] + f'\t{line}  // {MARK}\n' + s[j:]
    s = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_gemlight_native.h"  // {MARK}\n', 1)
    h.write_text(s); print('gemlight_native:', h.name)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    s += ('\n// ' + MARK + ': light passes drawn and skipped as invisible\n'
          'void Bj3GemLightReport(uint32_t drawn, uint32_t skipped) {\n'
          '  REXLOG_INFO("[gemlight] {} light passes drawn, {} skipped as invisible", drawn, skipped);\n'
          '}\n')
    g.write_text(s); print('gemlight_native: frame_hooks')
