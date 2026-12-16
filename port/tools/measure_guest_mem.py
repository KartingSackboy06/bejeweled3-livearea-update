#!/usr/bin/env python3
"""Samples the guest memory the Linux reference build has really touched (resident pages), per region, while it runs.

    python3 tools/measure_guest_mem.py <pid> [interval_s=5] [out.csv]

Host layout (sdk/src/system/xmemory.cpp, Linux): guest virtual 0x00000000-0xFFFFFFFF at host 0x1_0000_0000,
guest physical (512 MB) at host 0x2_0000_0000. The guest windows 0xA0000000-0xFFFFFFFF are views of physical memory,
so they are left out of the virtual sum (counting them would count physical pages twice).
"""
import sys, time

VBASE, PBASE = 0x1_0000_0000, 0x2_0000_0000
REGIONS = [  # name, host start, host end
    ('v00000000 (4K heap)', VBASE + 0x00000000, VBASE + 0x40000000),
    ('v40000000 (64K heap)', VBASE + 0x40000000, VBASE + 0x7F000000),
    ('v7F000000 (gpu/mmio)', VBASE + 0x7F000000, VBASE + 0x80000000),
    ('v80000000 (xex image)', VBASE + 0x80000000, VBASE + 0x90000000),
    ('v90000000 (xex 4K)', VBASE + 0x90000000, VBASE + 0xA0000000),
    ('physical (512M)', PBASE, PBASE + 0x20000000),
]


def sample(pid):
    tot = {name: 0 for name, _, _ in REGIONS}
    cur = None
    with open(f'/proc/{pid}/smaps') as f:
        for line in f:
            if '-' in line.split()[0] and not line.startswith(('Rss', 'Pss')) and line[0] in '0123456789abcdef':
                lo, hi = (int(x, 16) for x in line.split()[0].split('-'))
                cur = (lo, hi)
            elif line.startswith('Rss:') and cur:
                kb = int(line.split()[1])
                lo, hi = cur
                for name, s, e in REGIONS:
                    if lo < e and hi > s:  # mapping overlaps region; attribute proportionally to the overlap
                        frac = (min(hi, e) - max(lo, s)) / (hi - lo)
                        tot[name] += kb * frac
    return {k: v / 1024 for k, v in tot.items()}


def main():
    pid = int(sys.argv[1]); every = float(sys.argv[2]) if len(sys.argv) > 2 else 5
    out = open(sys.argv[3], 'w') if len(sys.argv) > 3 else None
    names = [n for n, _, _ in REGIONS]
    if out: out.write('t,' + ','.join(names) + ',total_mb\n')
    peak = {n: 0.0 for n in names}; peak_total = 0.0; t0 = time.time()
    while True:
        try:
            s = sample(pid)
        except (FileNotFoundError, ProcessLookupError):
            break
        total = sum(s.values())
        for n in names: peak[n] = max(peak[n], s[n])
        peak_total = max(peak_total, total)
        if out: out.write(f'{time.time()-t0:.0f},' + ','.join(f'{s[n]:.1f}' for n in names) + f',{total:.1f}\n'); out.flush()
        time.sleep(every)
    print('peak resident guest memory (MB):')
    for n in names: print(f'  {n:24s} {peak[n]:8.1f}')
    print(f'  {"TOTAL (peak of sum)":24s} {peak_total:8.1f}')


if __name__ == '__main__':
    main()
