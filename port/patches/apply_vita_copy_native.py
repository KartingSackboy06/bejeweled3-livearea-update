#!/usr/bin/env python3
"""The game's large copies (sub_825F8158, 825F80A8, 825F7FF8: XMemCpy and its cached/streaming forms, 128-byte vector loops)
through the native memcpy that sub_825DF500 already is (2026-12-19). 18 % of the main thread while pictures load.
Same arguments, same result (r3 = destination). Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app/generated/default'
MARK = 'apply_vita_copy_native.py'
files = sorted(root.glob('bejeweled3_recomp.*.cpp'))
for fn in ('825F8158', '825F80A8', '825F7FF8'):
    a = f'DEFINE_REX_FUNC(sub_{fn}) {{\n\tREX_FUNC_PROLOGUE();\n'
    hits = [p for p in files if a in p.read_text()]
    if len(hits) != 1:
        sys.exit(f'copy_native: sub_{fn} found in {len(hits)} files')
    s = hits[0].read_text()
    line = f'\tsub_825DF500(ctx, base); return;  // {MARK}\n'
    if a + line not in s:
        hits[0].write_text(s.replace(a, a + line))
        print('copy_native:', fn, 'in', hits[0].name)
