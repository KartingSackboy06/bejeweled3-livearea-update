#!/usr/bin/env python3
"""File path -> resource name without copying every path (res_path_block.cpp; 2026-12-19, NATIVE_REWRITE_PLAN.md). After
apply_vita_res_names.py. Off: norespath.txt. Check: respathcheck.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_res_path.py'
block = (pathlib.Path(__file__).parent / 'res_path_block.cpp').read_text()
todo = {}
a = 'DEFINE_REX_FUNC(sub_8243FA40) {\n\tREX_FUNC_PROLOGUE();\n'
hits = [p for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')) if 'DEFINE_REX_FUNC(sub_8243FA40) {' in p.read_text()]
if len(hits) != 1:
    sys.exit(f'res_path: sub_8243FA40 found in {len(hits)} files')
s = hits[0].read_text()
if MARK not in s:
    if s.count(a) != 1:
        sys.exit('res_path: the start of sub_8243FA40 was not found once')
    todo[hits[0]] = s.replace(a, f'bool Bejeweled3ResPath(PPCContext& ctx, uint8_t* base);  // {MARK}\n' + a +
                              f'\tif (Bejeweled3ResPath(ctx, base)) return;  // {MARK}\n')
p = root / 'src/bejeweled3_frame_hooks.cpp'
s = p.read_text()
if 'apply_vita_res_names.py' not in s:
    sys.exit('res_path: run apply_vita_res_names.py first')
if MARK not in s:
    todo[p] = s.rstrip('\n') + '\n' + block
for p, s in todo.items():
    p.write_text(s)
    print('res_path:', p.name)
