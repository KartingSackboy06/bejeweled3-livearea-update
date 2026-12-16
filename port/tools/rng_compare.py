#!/usr/bin/env python3
"""Lockstep gate, comparing side (OPTIMIZATION_RULES.md 4.1).

Reads two RNG traces written by the bejeweled3_rng_trace cvar (16-byte little-endian records:
game frame, generator address, value, caller; caller 0xFFFFFFFF marks an SRand with value = seed).

Generator addresses are heap addresses and differ between runs, so each generator is named by the order of its
first appearance (g0, g1, ...). Reported:
  - per generator: its stream of (value, caller) identical or a prefix of the other run's (the verdict)
  - the global order of (generator id, value, caller): first difference (informational)
  - frame alignment: whether draws happened on the same game frame (informational)
Exit status 0 when every generator's shorter stream is a prefix of the longer one, 1 otherwise.
Works on numpy arrays: the earlier pure-Python version (tuples for ~9 M records per trace) exhausted WSL's memory
and took the WSL VM down with it (2026-12-15).
    python3 rng_compare.py A/rng.bin B/rng.bin [--min-draws N]
"""
import argparse, hashlib, sys

import numpy as np

SEED_MARK = 0xFFFFFFFF


def load(path):
    t = np.fromfile(path, dtype='<u4')
    t = t[: len(t) // 4 * 4].reshape(-1, 4)
    # generator ids in order of first appearance
    uniq, first, inv = np.unique(t[:, 1], return_index=True, return_inverse=True)
    order = np.argsort(first)                    # uniq index -> rank by first appearance
    rank = np.empty_like(order); rank[order] = np.arange(len(order))
    gid = rank[inv].astype(np.uint32)
    # The frame field's top 8 bits are the drawing thread (1, 2, ... by first draw) in traces from 2026-12-15 on;
    # older traces have 0 there.
    return t[:, 0] & 0xFFFFFF, gid, t[:, 2], t[:, 3], t[:, 0] >> 24


def first_diff(a, b):
    n = min(len(a), len(b))
    if n == 0: return None
    neq = np.flatnonzero(a[:n] != b[:n])
    return int(neq[0]) if len(neq) else None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('a'); ap.add_argument('b')
    ap.add_argument('--min-draws', type=int, default=1000)
    # Calibration history (two runs of the unmodified build each, fps 30, seed 12345):
    # - slow menu prefix, anchor seed 211: g0 and g90 differed between identical runs (needed --ignore 0,90).
    # - fast menu prefix (tools/lockstep_run.sh), anchor seed 205: every generator identical, 5,376,207 draws.
    # So the default ignores nothing; --ignore stays for experiments.
    ap.add_argument('--ignore', default='', help='generator ids to skip (comma-separated)')
    args = ap.parse_args()
    ignore = {int(x) for x in args.ignore.split(',') if x.strip()}
    runs = []
    for name, path in (('A', args.a), ('B', args.b)):
        frame, gid, val, caller, thread = load(path)
        runs.append((frame, gid, val, caller, thread))
        key = np.stack([gid, val, caller], axis=1).astype('<u4').tobytes()
        print(f'{name}: {len(frame)} records ({int((caller == SEED_MARK).sum())} seeds, '
              f'{int(gid.max()) + 1 if len(gid) else 0} generators), last frame {int(frame[-1]) if len(frame) else 0}, '
              f'sequence hash {hashlib.sha256(key).hexdigest()[:16]}')
    (fa, ga, va, ca, ta), (fb, gb, vb, cb, tb) = runs

    ok, compared, bad = True, 0, []
    for g in range(int(max(ga.max(), gb.max())) + 1):
        ia, ib = np.flatnonzero(ga == g), np.flatnonzero(gb == g)
        n = min(len(ia), len(ib)); compared += n
        if n == 0 or g in ignore: continue
        dv =first_diff(va[ia[:n]], vb[ib[:n]]); dc = first_diff(ca[ia[:n]], cb[ib[:n]])
        d = min(x for x in (dv, dc) if x is not None) if (dv is not None or dc is not None) else None
        if d is not None:
            bad.append((g, d, ia[d], ib[d], len(ia), len(ib)))
    if bad:
        ok = False
        print(f'generators: {len(bad)} DIVERGE')
        for g, d, i, j, la, lb in bad[:10]:
            print(f'  g{g}: at its draw {d} (of {la} / {lb}): A {va[i]:#010x} from {ca[i]:#010x} frame {fa[i]} '
                  f'thread {ta[i]}, B {vb[j]:#010x} from {cb[j]:#010x} frame {fb[j]} thread {tb[j]}')
            for name, gg, tt, cc in (('A', ga, ta, ca), ('B', gb, tb, cb)):
                sel = gg == g
                pairs, counts = np.unique(np.stack([tt[sel], cc[sel]], axis=1), axis=0, return_counts=True)
                print(f'     {name} draws by (thread, caller): ' +
                      ', '.join(f'({t}, {c:#010x}) x{n}' for (t, c), n in zip(pairs, counts)))
    else:
        print(f'generators: every stream identical over the common draws ({compared} compared)')
    if compared < args.min_draws:
        ok = False
        print(f'only {compared} common draws < --min-draws {args.min_draws}: too short to be evidence')

    n = min(len(fa), len(fb))
    d = [x for x in (first_diff(ga, gb), first_diff(va, vb), first_diff(ca, cb)) if x is not None]
    print(f'global order: first difference at record {min(d)} of {n}' if d else
          f'global order: identical over the common {n} records')
    fd = first_diff(fa, fb)
    if fd is None:
        print('frames: every common record on the same game frame')
    else:
        print(f'frames: first different at record {fd} (A frame {fa[fd]}, B frame {fb[fd]}); '
              f'{int((fa[:n] == fb[:n]).sum())}/{n} same')
    print('LOCKSTEP PASS' if ok else 'LOCKSTEP FAIL')
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
