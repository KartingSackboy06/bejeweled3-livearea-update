#!/usr/bin/env python3
"""Last step of a release build: the program no longer looks for the switch files (ux0:data/bejeweled3/<name>.txt) used for measuring and comparing while
the port was made, nor for screenshot and tap requests. A switch's name becomes "", a file that is never there.
Usage: apply_vita_release.py <tree>"""
import pathlib, re, sys
KEEP = {'readlist.txt', 'clocks.txt'}  # readlist: written by the program itself (files to read ahead); clocks: the player's own clock rates
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else '~/bj3vita').expanduser()
name = re.compile(r'"ux0:/?data/bejeweled3/([A-Za-z_0-9%]+\.(?:txt|req|raw|tmp|out|wav))"')
files = blanked = 0
for top in ('app/src', 'app/thirdparty/plume', 'app/generated', 'sdk/src'):
    for p in sorted((root / top).rglob('*')):
        if p.suffix not in ('.cpp', '.h', '.c', '.inc') or not p.is_file():
            continue
        s = p.read_bytes().decode('utf-8', 'surrogateescape')
        if 'data/bejeweled3/' not in s:
            continue
        n = 0
        def put(m):
            global blanked
            if m[1] in KEEP:
                return m[0]
            blanked += 1
            return '""'
        t = name.sub(put, s)
        if t != s:
            p.write_bytes(t.encode('utf-8', 'surrogateescape'))
            files += 1
left = {m[1] for top in ('app/src', 'app/generated/hot') for p in (root / top).rglob('*') if p.is_file() and p.suffix in ('.cpp', '.h')
        for m in name.finditer(p.read_text(errors='replace'))}
assert left <= KEEP, left
for p in (root / 'app/generated').rglob('*.h'):
    if p.name in ('bj3_modetest.h', 'bj3_powergems.h'):
        sys.exit(f'release: {p} is a test patch: use patches/ORDER, not ORDER_DEV')
print(f'release: {blanked} switch files gone from {files} sources, kept: {sorted(left)}')
