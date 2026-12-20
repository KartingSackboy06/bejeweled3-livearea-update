#!/usr/bin/env python3
"""Build time (2026-12-18): the localized natives in more, smaller source files.

bejeweled3_hot_guest.cpp (the 84 hottest copies) took 141 s to compile alone and each of the 8 bulk shards 70-92 s, so a
change in one native header cost 80-165 s. The hook lists (generated/hot/localized_hooks*.inc) are split into parts, each
compiled by its own src/cpu/bejeweled3_hot_part_<list>_<k>.cpp. Copies that call each other stay together as far as
the size limit allows (the compiler can inline between them). The hooks themselves do not change.
Run last of all hot patches (apply_vita_touch_prompts.py edits the lists). --dry prints the parts only.
Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import re
import sys

dry = '--dry' in sys.argv
args = [a for a in sys.argv[1:] if not a.startswith('--')]
app = pathlib.Path(args[0] if args else pathlib.Path.home() / 'bj3vita') / 'app'
hot, cpu = app / 'generated/hot', app / 'src/cpu'
MARK = 'apply_vita_hot_split.py'
PARTS = {'': 5, **{f'_{k}': 2 for k in range(8)}}


def entries(text):
    """[(address, [its lines])] of a hook list, and the lines before the first entry."""
    head, out, cur = [], [], []
    for line in text.splitlines():
        if line.startswith('#include') or line.startswith('BEJEWELED3_HOT_HOOK') or cur:
            cur.append(line)
            m = re.match(r'BEJEWELED3_HOT_HOOK\w*\(([0-9A-F]{8}),', line)
            if m:
                out.append([m[1], cur])
                cur = []
            elif line and not line.startswith('#include'):
                sys.exit(f'hot_split: unexpected line in a hook list: {line[:90]!r}')
        else:
            head.append(line)
    if any(cur):
        sys.exit(f'hot_split: lines after the last hook: {cur[:2]}')
    return head, out


def split(items, parts):
    """Groups of addresses: merge along the calls, heaviest first, while a group stays under the limit; then pack."""
    size, calls = {}, {}
    names = {a for a, _ in items}
    for a, lines in items:
        text = ''
        for inc in re.findall(r'#include "([^"]+)"', '\n'.join(lines)):
            f = hot / inc if (hot / inc).exists() else app / 'src' / inc
            text += f.read_text()
        size[a] = len(text)
        calls[a] = {}
        for b in re.findall(r'\bsub_([0-9A-F]{8})\(ctx', text):
            if b in names and b != a:
                calls[a][b] = calls[a].get(b, 0) + 1
    limit = sum(size.values()) / parts * 1.08
    group = {a: frozenset([a]) for a in size}
    for n, a, b in sorted(((n, a, b) for a in calls for b, n in calls[a].items()), key=lambda e: (-e[0], e[1], e[2])):
        if group[a] is not group[b] and sum(size[x] for x in group[a] | group[b]) <= limit:
            g = group[a] | group[b]
            for x in g:
                group[x] = g
    bins = [[0, set()] for _ in range(parts)]
    for g in sorted(set(group.values()), key=lambda g: (-sum(size[x] for x in g), min(g))):
        b = min(bins, key=lambda b: b[0])
        b[0] += sum(size[x] for x in g)
        b[1] |= g
    part = {x: k for k, b in enumerate(bins) for x in b[1]}
    edges = [(a, b) for a in calls for b in calls[a]]
    cut = sum(part[a] != part[b] for a, b in edges)
    return part, [b[0] // 1024 for b in bins], len(edges), cut


sources, plan = [], []
for tag, parts in PARTS.items():
    inc = hot / f'localized_hooks{tag}.inc'
    text = inc.read_text()
    files = [f'bejeweled3_hot_part{tag or "_h"}_{k}.cpp' for k in range(1, parts)]
    sources += files
    if MARK in text:
        continue
    head, items = entries(text)
    part, kb, edges, cut = split(items, parts)
    print(f'hot_split: {inc.name}: {len(items)} hooks -> KB of copies {kb}; {cut} of {edges} calls cross parts')
    for k in range(parts):
        body = [l for a, lines in items if part[a] == k for l in lines]
        name = inc if k == 0 else hot / f'localized_hooks{tag or "_h"}_part{k}.inc'
        title = head if k == 0 else [f'// Part {k} of {inc.name}.']
        plan.append((name, '\n'.join([f'// {MARK}: part {k} of {parts}'] + title + [''] + body) + '\n'))
if dry:
    sys.exit(0)

for tag, parts in PARTS.items():
    for k in range(1, parts):
        plan.append((cpu / f'bejeweled3_hot_part{tag or "_h"}_{k}.cpp',
                     f'// {MARK}: part {k} of the hook list localized_hooks{tag}.inc, compiled on its own.\n'
                     '#include "cpu/bejeweled3_hot_prelude.h"\n\n'
                     f'#include "../../generated/hot/localized_hooks{tag or "_h"}_part{k}.inc"\n'))
for name, text in plan:
    if not name.exists() or name.read_text() != text:
        name.write_text(text)

cm = app / 'CMakeLists.txt'
s = cm.read_text()
if MARK not in s:
    a = '    src/cpu/bejeweled3_hot_shard_7.cpp\n'
    b = '    src/cpu/bejeweled3_hot_shard_6.cpp src/cpu/bejeweled3_hot_shard_7.cpp)\n'
    if s.count(a) != 1 or s.count(b) != 1:
        sys.exit('hot_split: CMakeLists.txt anchors not found once')
    lst = ''.join(f'    src/cpu/{f}\n' for f in sources)
    s = s.replace(a, a + f'    # {MARK}\n' + lst)
    s = s.replace(b, b[:-2] + '\n' + lst.rstrip('\n') + ')\n')
    cm.write_text(s)
    print('hot_split: CMakeLists.txt')
