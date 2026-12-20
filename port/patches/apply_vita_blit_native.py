#!/usr/bin/env python3
"""Native vertex builder of the game's D3D image blit (sub_825652B0), blit_native_block.h (2026-12-18).
The generated hot copy n_825652B0.h runs bejeweled3::blit::VertBuild first; it returns false (recompiled body runs)
when ux0:data/bejeweled3/noblit.txt exists. Idempotent; re-run after every codegen (restore.sh)."""
import sys, pathlib, shutil
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_blit_native.py'
here = pathlib.Path(__file__).parent
shutil.copyfile(here / 'blit_native_block.h', root / 'generated/hot/bj3_blit_native.h')
shutil.copyfile(here / 'small_native_block.h', root / 'generated/hot/bj3_small_native.h')
h = root / 'generated/hot/n_825652B0.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('blit_native: n_825652B0 Native() not found once')
    s = s.replace('#pragma once\n', '#pragma once\n#include "bj3_blit_native.h"  // ' + MARK + '\n', 1)
    s = s.replace(a, a + '  if (::bejeweled3::blit::VertBuild(ctx, base)) return;  // ' + MARK + '\n')
    h.write_text(s); print('blit_native: n_825652B0')

h = root / 'generated/hot/n_825661E0.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('blit_native: n_825661E0 Native() not found once')
    s = s.replace('#pragma once\n', '#pragma once\n#include "bj3_blit_native.h"  // ' + MARK + '\n', 1)
    s = s.replace(a, a + '  if (::bejeweled3::blit::XformBlit(ctx, base)) return;  // ' + MARK + '\n')
    h.write_text(s); print('blit_native: n_825661E0')

h = root / 'generated/hot/n_82564738.h'
s = h.read_text()
if MARK not in s:
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1: sys.exit('blit_native: n_82564738 Native() not found once')
    s = s.replace('#pragma once\n', '#pragma once\n#include "bj3_blit_native.h"  // ' + MARK + '\n', 1)
    s = s.replace(a, a + '  if (::bejeweled3::blit::g_capture) ::bejeweled3::blit::g_capture_bad = true;  // ' + MARK + ': a blit the capture does not see\n')
    h.write_text(s); print('blit_native: n_82564738')
