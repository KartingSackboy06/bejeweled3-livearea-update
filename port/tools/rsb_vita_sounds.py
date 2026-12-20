#!/usr/bin/env python3
"""The game's sounds for the Vita's own sound engine (port/patches/sound_engine.cpp; 2026-12-19).

    python3 rsb_vita_sounds.py <main.rsb> <out main.rsb> <out sounds.bin> [--jobs N] [--report]

Takes every sound effect (XMA2 in a RIFF file) and the music module (Impulse Tracker) out of main.rsb and writes them to
sounds.bin: effects as 4-bit ADPCM, which the Vita decodes almost for free, the module as it is. main.rsb keeps a 64-byte
marker in place of each, so the game no longer holds ~30 MB of sound data in its memory. Input: the player's own main.rsb
(before or after rsb_vita_repack.py). Both outputs are derived game data: never in a repo or the VPK. Needs ffmpeg.

sounds.bin (little-endian): "BJ3S", version, count, data start; then 64 bytes per entry:
  u32 kind (1 effect, 2 module), channels, rate stored, rate of the original, frames stored, frames in all (the rest is
  silence), offset, bytes; u64 key (FNV-1a of the first 4096 bytes of the original); u32 flags (1 = both sides alike, stored
  once, 2 = 16-bit samples, interleaved, instead of ADPCM); u32 bytes of the original; 16 bytes 0.
Effect data: blocks of 256 frames; per channel s16 first sample, u8 step index, u8 0, 128 bytes of IMA nibbles (low first;
the first nibble of a block is applied to the first sample)."""
import argparse
import concurrent.futures as cf
import os
import struct
import subprocess
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rsb_vita_repack import be, put, align, read_filelist  # noqa: E402

BLOCK = 256
PCM_BELOW, PCM_MAX = 18.0, 150 * 1024  # short noisy sounds ADPCM spoils (gems landing) stay 16-bit: +3.7 MB
STEP = np.array([7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97,
                 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724,
                 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026,
                 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500,
                 20350, 22385, 24623, 27086, 29794, 32767], np.int32)
MOVE = np.array([-1, -1, -1, -1, 2, 4, 6, 8], np.int32)


def fnv(b):
    h = 0xcbf29ce484222325
    for c in b[:4096]:
        h = ((h ^ c) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return h


def ima_encode(x):
    """x: int16 of one channel -> (bytes of all blocks [n, 132], decoded int16). Every block is encoded from several first
    step sizes at once, and the one with the smallest error is kept."""
    n = (len(x) + BLOCK - 1) // BLOCK
    b = np.zeros(n * BLOCK, np.int32)
    b[:len(x)] = x
    b = b.reshape(n, BLOCK)
    d = np.abs(np.diff(b[:, :17], axis=1)).mean(1)
    mid = np.clip(np.searchsorted(STEP, d), 0, 88)
    start = np.clip(mid[:, None] + np.array([-24, -16, -10, -5, 0, 5, 10, 18]), 0, 88).astype(np.int32)
    pred = np.repeat(b[:, :1], 8, 1)
    first = pred.copy()
    idx = start.copy()
    err = np.zeros(pred.shape, np.float64)
    nib = np.zeros((BLOCK,) + pred.shape, np.uint8)
    dec = np.zeros((BLOCK,) + pred.shape, np.int16)
    for i in range(BLOCK):
        s = STEP[idx]
        want = b[:, i:i + 1]
        diff = want - pred
        neg = diff < 0
        m = np.minimum((np.abs(diff) * 4) // s, 7)
        best_e = best_p = best_m = None
        for c in (m, np.maximum(m - 1, 0), np.minimum(m + 1, 7)):  # the decoder rounds: try the neighbours as well
            delta = (s >> 3) + np.where(c & 4, s, 0) + np.where(c & 2, s >> 1, 0) + np.where(c & 1, s >> 2, 0)
            p = np.clip(pred + np.where(neg, -delta, delta), -32768, 32767)
            e = np.abs(want - p)
            if best_e is None:
                best_e, best_p, best_m = e, p, c
            else:
                t = e < best_e
                best_e, best_p, best_m = np.where(t, e, best_e), np.where(t, p, best_p), np.where(t, c, best_m)
        pred = best_p
        err += best_e.astype(np.float64) ** 2
        nib[i] = best_m | (neg << 3)
        dec[i] = pred
        idx = np.clip(idx + MOVE[best_m], 0, 88)
    k = err.argmin(1)
    r = np.arange(n)
    nb = nib[:, r, k].T
    out = np.zeros((n, 4 + BLOCK // 2), np.uint8)
    f = first[r, k].astype('<i2')
    out[:, :2] = f.view(np.uint8).reshape(n, 2)
    out[:, 2] = start[r, k]
    out[:, 4:] = nb[:, 0::2] | (nb[:, 1::2] << 4)
    return out, dec[:, r, k].T.reshape(-1)[:len(x)]


def convert(job):
    name, data = job
    p = 12
    chunks = {}
    while p + 8 <= len(data):
        n = struct.unpack('<I', data[p + 4:p + 8])[0]
        chunks[bytes(data[p:p + 4])] = (p + 8, n)
        p += 8 + n + (n & 1)
    f = chunks[b'fmt '][0]
    tag, ch, rate = struct.unpack('<HHI', data[f:f + 8])
    total = struct.unpack('<I', data[f + 18 + 18:f + 18 + 22])[0] if tag == 0x166 else 0
    r = subprocess.run(['ffmpeg', '-v', 'error', '-i', 'pipe:0', '-f', 's16le', '-'], input=bytes(data), capture_output=True)
    x = np.frombuffer(r.stdout, '<i2')
    x = x[:len(x) // ch * ch].reshape(-1, ch)
    if not len(x):
        raise SystemExit(f'{name}: ffmpeg could not decode it: {r.stderr[:200]}')
    x = x[:total] if total else x
    total = total or len(x)
    loud = np.nonzero(np.abs(x.astype(np.int32)).max(1) > 2)[0]
    keep = min(len(x), align(int(loud[-1]) + 1 if len(loud) else 1, BLOCK))
    same = ch == 2 and bool(np.abs(x[:, 0].astype(np.int32) - x[:, 1]).max() <= 2)
    y = x[:keep, :1] if same else x[:keep]
    enc = [ima_encode(y[:, c]) for c in range(y.shape[1])]
    blob = np.stack([e[0] for e in enc], 1).tobytes()
    dec = np.stack([e[1] for e in enc], 1).astype(np.float64)
    noise = ((dec - y) ** 2).mean()
    snr = 10 * np.log10(max((y.astype(np.float64) ** 2).mean(), 1e-9) / max(noise, 1e-9))
    flags = int(same)
    if snr < PCM_BELOW and len(blob) < PCM_MAX:
        flags |= 2
        blob = np.pad(y, ((0, align(keep, BLOCK) - keep), (0, 0))).astype('<i2').tobytes()
    return dict(kind=1, name=name, ch=y.shape[1], rate=rate, orate=rate, keep=keep, total=total, flags=flags, blob=blob,
                key=fnv(data), size=len(data), snr=snr)


def marker(i, kind, size):
    return struct.pack('<4sIIII', b'BJ3s', i, kind, size, 0).ljust(64, b'\0')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src')
    ap.add_argument('dst')
    ap.add_argument('sounds')
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--report', action='store_true')
    a = ap.parse_args()
    src = open(a.src, 'rb').read()
    hdr = bytearray(src[:be(src, 0x0C)])
    assert hdr[:4] == b'rsb1' and be(hdr, 4) == 3, 'not a big-endian RSB v3'
    ngrp, gbeg, geach = be(hdr, 0x28), be(hdr, 0x2C), be(hdr, 0x30)
    npool, pbeg, peach = be(hdr, 0x48), be(hdr, 0x4C), be(hdr, 0x50)
    groups, jobs, index, mods = [], [], {}, []
    for gi in range(ngrp):
        e = gbeg + gi * geach
        w = [be(hdr, e + 128 + 4 * k) for k in range(19)]
        g = bytearray(src[w[0]:w[0] + w[1]])
        assert g[:4] == b'rsgp'
        files = [(p, t, n, be(g, p + 4), be(g, p + 8)) for p, t, n in read_filelist(g, be(g, 0x4C), be(g, 0x48))]
        p0, z, size = be(g, 0x18), be(g, 0x1C), be(g, 0x20)
        hit = {}
        if z == size:
            for p, t, n, o, s in files:
                d = bytes(g[p0 + o:p0 + o + s])
                if t == 0 and (d[:4] == b'RIFF' or d[:4] == b'IMPM'):
                    k = (fnv(d), s, d)
                    if k not in index:  # the languages share most of their voices
                        index[k] = len(index)
                        (mods if d[:4] == b'IMPM' else jobs).append((index[k], n, d))
                    hit[p] = index[k]
        groups.append((e, w, g, files, hit))
    assert jobs, 'no sounds found: already converted?'
    print(f'{sum(len(x[4]) for x in groups)} sound files, {len(jobs)} different effects, {len(mods)} module', flush=True)
    ent = {}
    with cf.ProcessPoolExecutor(a.jobs) as ex:
        for (i, n, d), r in zip(jobs, ex.map(convert, [(n, d) for _, n, d in jobs], chunksize=2)):
            ent[i] = r
    for i, n, d in mods:
        ent[i] = dict(kind=2, name=n, ch=0, rate=0, orate=0, keep=0, total=0, flags=0, blob=d, key=fnv(d), size=len(d), snr=0)
    count = len(ent)
    start = align(16 + 64 * count, 4096)
    pos, table, body = start, b'', []
    for i in range(count):
        r = ent[i]
        table += struct.pack('<8IQ2I', r['kind'], r['ch'], r['rate'], r['orate'], r['keep'], r['total'], pos, len(r['blob']),
                             r['key'], r['flags'], r['size']).ljust(64, b'\0')
        pad = align(len(r['blob']), 512)
        body.append(r['blob'] + b'\0' * (pad - len(r['blob'])))
        pos += pad
        if a.report:
            print(f"  {i:3} {r['name']}: {r['ch']} ch {r['rate']} Hz {r['keep'] / max(r['rate'], 1):.2f} of "
                  f"{r['total'] / max(r['rate'], 1):.2f} s, {len(r['blob']) // 1024} KB, SNR {r['snr']:.1f} dB{' -> 16 bit' if r['flags'] & 2 else ''}")
    open(a.sounds, 'wb').write((struct.pack('<4s3I', b'BJ3S', 1, count, start) + table).ljust(start, b'\0') + b''.join(body))
    # main.rsb again, with the markers: other files keep their 4 KB alignment, markers are packed behind them
    out, sizes = [], {}
    for gi, (e, w, g, files, hit) in enumerate(groups):
        if not hit:
            out.append(bytes(g))
            continue
        p0, size, p1 = be(g, 0x18), be(g, 0x20), be(g, 0x28)
        tail = bytes(g[p1:])
        assert p1 == p0 + size, 'group layout not as expected'
        part = bytearray()
        placed = {}
        old = bytes(g[p0:p0 + size])
        for p, t, n, o, s in sorted((f for f in files if f[1] == 0 and f[0] not in hit), key=lambda f: f[3]):
            if (o, s) not in placed:
                part += b'\0' * (align(len(part), 4096) - len(part))
                placed[(o, s)] = len(part)
                part += old[o:o + s]
            put(g, p + 4, placed[(o, s)])
        part += b'\0' * (align(len(part), 4096) - len(part))
        for p, i in hit.items():
            put(g, p + 4, len(part))
            put(g, p + 8, 64)
            part += marker(i, ent[i]['kind'], ent[i]['size'])
        part += b'\0' * (align(len(part), 4096) - len(part))
        ns, np1 = len(part), p0 + len(part)
        put(g, 0x1C, ns), put(g, 0x20, ns), put(g, 0x28, np1)
        for k in (6, 7, 8):
            assert w[k] == size
            put(hdr, e + 128 + 4 * k, ns)
        assert w[9] == p1
        put(hdr, e + 128 + 4 * 9, np1)
        sizes[gi] = np1
        out.append(bytes(g[:p0]) + bytes(part) + tail)
    pos, body = be(hdr, 0x0C), bytearray()
    for gi in sorted(range(ngrp), key=lambda i: groups[i][1][0]):
        put(hdr, groups[gi][0] + 128, pos)
        put(hdr, groups[gi][0] + 132, len(out[gi]))
        body += out[gi] + b'\0' * (align(len(out[gi]), 4096) - len(out[gi]))
        pos = be(hdr, 0x0C) + len(body)
    for pi in range(npool):  # a pool holds the largest header + main part of its groups
        users = [gi for gi in range(ngrp) if groups[gi][1][2] == pi]
        if any(gi in sizes for gi in users):
            f = pbeg + pi * peach + 128
            assert be(hdr, f) == max(groups[gi][1][9] for gi in users)
            put(hdr, f, max(sizes.get(gi, groups[gi][1][9]) for gi in users))
    open(a.dst, 'wb').write(bytes(hdr) + bytes(body))
    eff = [r for r in ent.values() if r['kind'] == 1]
    snr = sorted(r['snr'] for r in eff)
    print(f"effects {sum(len(r['blob']) for r in eff) / 1e6:.1f} MB, SNR lowest {snr[0]:.1f}, middle {snr[len(snr) // 2]:.1f} dB; "
          f"main.rsb {len(src) / 1e6:.1f} -> {(len(hdr) + len(body)) / 1e6:.1f} MB")


if __name__ == '__main__':
    main()
