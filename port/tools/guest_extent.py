#!/usr/bin/env python3
"""Which guest pages a running Linux reference build has touched, per guest region, and the highest one.

Sizes the Vita's compacted guest window: each region gets a slice that must reach its highest touched address.
Reads /proc/<pid>/pagemap (bit 63 = present, bit 62 = swapped; readable by the owner without root) over the guest
reservation (virtual membase 0x100000000, 4.5 GiB, sdk/src/system/xmemory.cpp). Samples repeatedly and keeps the
union, so pages touched once and dropped later still count.
    python3 guest_extent.py <pid> [interval_s=10] [out.txt] [virtual_membase=0x100000000]
The membase is the first free 2^n from 2^32 up (xmemory.cpp), usually 0x100000000; the startup log prints it.
"""
import os, sys, time

import numpy as np

BASE = 0x100000000          # virtual_membase (physical_membase = BASE + 0x100000000)
PAGE = 4096
REGIONS = [  # name, host offset from BASE, size
    ('v00000000 (4K virtual)', 0x00000000, 0x40000000),
    ('v40000000 (64K virtual)', 0x40000000, 0x40000000),
    ('v80000000 (xex 64K)', 0x80000000, 0x10000000),
    ('v90000000 (xex 4K)', 0x90000000, 0x10000000),
    ('physical (A0/C0/E0 views)', 0x100000000, 0x20000000),
]


def sample(pid, union):
    with open(f'/proc/{pid}/pagemap', 'rb') as f:
        for i, (_, off, size) in enumerate(REGIONS):
            f.seek((BASE + off) // PAGE * 8)
            ent = np.frombuffer(f.read(size // PAGE * 8), dtype='<u8')
            union[i] |= (ent >> np.uint64(62)) != 0


def report(union, out):
    lines = []
    total = 0
    for (name, _, size), bits in zip(REGIONS, union):
        idx = np.flatnonzero(bits)
        n = len(idx) * PAGE; total += n
        hi = (idx[-1] + 1) * PAGE if len(idx) else 0
        lines.append(f'{name:28} touched {n / 2**20:8.1f} MiB  highest offset {hi / 2**20:8.1f} MiB '
                     f'(of {size / 2**20:.0f})')
        # where the touched pages sit: 16 MiB buckets with any use
        if len(idx):
            b = np.unique(idx * PAGE // (16 << 20))
            lines.append(f'{"":28} 16 MiB buckets used: {len(b)} -> ' + ' '.join(str(int(x) * 16) for x in b[:40]))
    lines.append(f'total touched {total / 2**20:.1f} MiB')
    text = '\n'.join(lines)
    print(text)
    if out:
        open(out, 'w').write(text + '\n')


def main():
    pid = int(sys.argv[1]); every = float(sys.argv[2]) if len(sys.argv) > 2 else 10
    out = sys.argv[3] if len(sys.argv) > 3 else None
    global BASE
    if len(sys.argv) > 4:
        BASE = int(sys.argv[4], 0)
    union = [np.zeros(size // PAGE, dtype=bool) for _, _, size in REGIONS]
    while os.path.exists(f'/proc/{pid}'):
        try:
            sample(pid, union)
        except (OSError, ValueError):
            break
        time.sleep(every)
    report(union, out)


if __name__ == '__main__':
    main()
