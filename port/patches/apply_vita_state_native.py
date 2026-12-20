#!/usr/bin/env python3
"""The game's render state manager in native code (state_native_block.h; 2026-12-18, NATIVE_REWRITE_PLAN.md): set a state,
set shader constants, remember, undo, send to the device. Before apply_vita_hot_split.py. Off: nostate.txt. Check:
statecheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_state_native.py'
here = pathlib.Path(__file__).parent
HOOKS = {'8246C978': 'HookSet', '825322A8': 'HookConstants<208>', '82532230': 'HookConstants<192>', '8246CBD0': 'HookUndo',
         '8246CD00': 'HookPop', '8246CCB0': 'HookPush', '8246B3D0': 'HookFlush'}
todo = {}
for addr, fn in HOOKS.items():
    h = root / f'generated/hot/n_{addr}.h'
    s = h.read_text()
    if MARK in s:
        continue
    a = 'inline void Native(PPCContext& ctx, uint8_t* base) {\n'
    if s.count(a) != 1 or s.count('#pragma once\n') != 1:
        sys.exit(f'state_native: {h.name}: Native() not found once')
    s = s.replace(a, a + f'  if (::bejeweled3::state::{fn}(ctx, base)) return;  // {MARK}\n')
    todo[h] = s.replace('#pragma once\n', f'#pragma once\n#include "bj3_state_native.h"  // {MARK}\n', 1)
g = root / 'src/bejeweled3_frame_hooks.cpp'
s = g.read_text()
if MARK not in s:
    todo[g] = s + f'''
// {MARK}: check mode reports (statecheck.txt)
void Bj3StateReport(const char* what, uint64_t calls, uint64_t bad) {{
  REXLOG_INFO("[statecheck] {{}}: {{}} calls, {{}} wrong{{}}", what, calls, bad, bad ? " MISMATCH" : "");
}}
'''
s = todo.get(g, s)
NOTE = f'// {MARK}: check mode counts'
if NOTE not in s:
    todo[g] = s + f'''
{NOTE}
void Bj3StateNote(const char* what, uint64_t slots, uint64_t count) {{
  REXLOG_INFO("[statecheck] {{}}: {{}} of {{}} slots", what, count, slots);
}}
'''
dst = root / 'generated/hot/bj3_state_native.h'
if not dst.exists() or dst.read_text() != (here / 'state_native_block.h').read_text():
    shutil.copyfile(here / 'state_native_block.h', dst)
for p, s in todo.items():
    p.write_text(s)
    print('state_native:', p.name)
