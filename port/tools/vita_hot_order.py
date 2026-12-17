#!/usr/bin/env python3
"""Make hot_order.ld (GNU ld --section-ordering-file) from [prof] perf.log files and the link map.

usage: vita_hot_order.py <bejeweled3.map> <out hot_order.ld> <perf.log>...
Main_XThread entries weigh 3x, inclusive entries 0.05x. Only recompiled functions are ordered:
.text.__imp__sub_X, hook wrappers .text.sub_X and hand/localized natives (n_X / h_X ::Native).
"""
import re, sys, collections
mapf, outf, logs = sys.argv[1], sys.argv[2], sys.argv[3:]
w = collections.Counter()
for f in logs:
    cur = None
    for l in open(f, errors='replace'):
        if '[prof]' not in l: continue
        m = re.search(r'thread (\S+):', l)
        if m: cur = m.group(1); continue
        m = re.search(r'\[prof\]\s+(self|inclusive): (.*)', l)
        if not m: continue
        k = 3.0 if (cur and 'Main_X' in cur) else 1.0
        if m.group(1) == 'inclusive': k *= 0.05
        for n, p in re.findall(r'(\S+) ([\d.]+)%', m.group(2)):
            a = re.search(r'([0-9A-F]{8})', n)
            if a: w[a.group(1)] += k * float(p)
pat = re.compile(r'^ (\.text\.(?:__imp__sub_|sub_)([0-9A-F]{8})|\.text\.\S*hot\d+[nh]_([0-9A-F]{8})6Native\S*)')
secs = collections.defaultdict(list)
for l in open(mapf, errors='replace'):
    m = pat.match(l)
    if m:
        name = m.group(1).split()[0]
        secs[m.group(2) or m.group(3)].append(name)
out, seen = [], set()
for a, _ in w.most_common():
    for s in secs.get(a, []):
        if s not in seen: seen.add(s); out.append(s)
open(outf, 'w').write('.text : {\n' + ''.join(f'  *({s})\n' for s in out) + '}\n')
print(f'{len(w)} hot addresses, {len(out)} sections -> {outf}')
