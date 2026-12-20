#!/usr/bin/env python3
"""Put the PS Vita control art (vita_controls_art.py) into the player's Vita main.rsb.

Run by the player on their own data (the output is derived game data: never in a repo or the VPK):

  rsb_vita_controls.py main.rsb main_out.rsb

What it changes, all in the LoadingThread_720 group:
- the pixels of IMAGE_XBOXBUTTONS_BEJEWELED3_{A,B,X,Y,LEFT,RIGHT}, IMAGE_XBOXCONTROLLER{ADVANCED,CLASSIC}_LAYOUT
  and IMAGE_XBOXCONTROLLERICON_* in their atlases (LIN_DXT4_5 textures: only the 4x4 blocks under each image are
  encoded again, every other block keeps its bytes);
- the y of the Controls-menu label anchors (IMAGE_XBOXCONTROLLER*_<n>, 1x1 images whose x/y place the labels), so
  the labels are ordered as the Vita's buttons are and no two callout lines cross: left Hint, Move, Swap, Restart;
  right Zen Options, Swap Left/Up/Right/Down (Blitz) or Select (Primary), Pause.
The group's data is compressed again and the groups after it move; nothing else changes.

Anchor n -> label (from the 360 screen): 1 Hint, 2 Restart, 3 Move, 4 Swap, 5 Pause, 6 Zen Options, then Blitz
7 Swap Left, 8 Swap Up, 9 Swap Right, 10 Swap Down; Primary 7 Select. The line of a label meets the image edge at
y_line = (y - 224) * 0.6 + 8 (y in the 1200-high space, the layout drawn at y 224).
"""
import argparse, os, re, struct, sys, zlib
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rsb_vita_repack import be, put, align, read_filelist, encode_dxt5_xenos, decode_dxt5_xenos  # noqa: E402
import vita_controls_art  # noqa: E402

GROUP = 'LoadingThread_720'
ALIGN = 4096
LINE = lambda y_line: round((y_line - 8) / 0.6 + 224)
ANCHORS = {
    # left: Hint 13, Move 117, Swap 214, Restart 294 (line rows of the art)
    'ADVANCED_1': LINE(13), 'ADVANCED_3': LINE(117), 'ADVANCED_4': LINE(214), 'ADVANCED_2': LINE(294),
    # right: Zen 6, Swap Left 70, Up 137, Right 211, Down 278, Pause 350
    'ADVANCED_6': LINE(6), 'ADVANCED_7': LINE(70), 'ADVANCED_8': LINE(137), 'ADVANCED_9': LINE(211),
    'ADVANCED_10': LINE(278), 'ADVANCED_5': LINE(350),
    'CLASSIC_1': LINE(13), 'CLASSIC_3': LINE(117), 'CLASSIC_4': LINE(214), 'CLASSIC_2': LINE(294),
    # right: Zen 6, Select 137, Pause 258
    'CLASSIC_6': LINE(6), 'CLASSIC_7': LINE(137), 'CLASSIC_5': LINE(258),
}


class Manifest:
    """Binary manifest image records. Record (o = its id-string field): u32 id, u32 path, u16[10] {0, 2, 4, aflags,
    x, y, ax, ay, aw, ah}, u16 rows, u16 cols, u32 parent atlas id."""

    def __init__(self, hdr):
        self.hdr = hdr
        self.resinfo, self.pool = be(hdr, 0x64), be(hdr, 0x68)

    def string(self, rel):
        e = self.hdr.index(b'\0', self.pool + rel)
        return bytes(self.hdr[self.pool + rel:e]).decode('latin1')

    def records(self, pattern):
        out = {}
        for m in re.finditer(rb'IMAGE_[A-Z0-9_]+\|720\0', bytes(self.hdr[self.pool:])):
            ident = m.group()[:-5].decode()
            if not re.fullmatch(pattern, ident):
                continue
            key = struct.pack('>I', m.start())
            o = self.resinfo
            while True:
                o = self.hdr.find(key, o, self.pool)
                if o < 0 or o % 4 == 0:
                    break
                o += 1
            if o >= 0:
                out[ident] = o
        return out

    def rect(self, o):
        v = struct.unpack_from('>10H', self.hdr, o + 8)
        return v[6], v[7], v[8], v[9], self.string(be(self.hdr, o + 32)).split('|')[0]

    def set_y(self, o, y):
        struct.pack_into('>H', self.hdr, o + 8 + 10, y)


def paste_blocks(tex, pitch, tw, th, img, ax, ay):
    """Replace the texels of rect (ax, ay, img size) in a LIN_DXT4_5 texture (bytes, in place). Only the blocks the
    rect touches are encoded again; texels of those blocks outside the rect keep their decoded values."""
    w, h = img.size
    bx0, by0, bx1, by1 = ax // 4, ay // 4, (ax + w + 3) // 4, (ay + h + 3) // 4
    # decode the block rows involved (whole rows: the decoder works on rows)
    rows = bytes(tex[by0 * pitch:by1 * pitch])
    dec = decode_dxt5_xenos(rows, tw, (by1 - by0) * 4, pitch)  # (rows*4, tw, 4) ARGB
    sub = dec[:, bx0 * 4:bx1 * 4].copy()
    a = np.asarray(img.convert('RGBA'))
    argb = a[..., [3, 0, 1, 2]]
    sub[ay - by0 * 4:ay - by0 * 4 + h, ax - bx0 * 4:ax - bx0 * 4 + w] = argb
    sw, sh = (bx1 - bx0) * 4, (by1 - by0) * 4
    enc, epitch = encode_dxt5_xenos(np.ascontiguousarray(sub).tobytes(), sw, sh, sw * 4)
    nb = (bx1 - bx0) * 16
    for r in range(by1 - by0):
        dst = (by0 + r) * pitch + bx0 * 16
        tex[dst:dst + nb] = enc[r * epitch:r * epitch + nb]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('src')
    ap.add_argument('dst')
    ap.add_argument('--buttons', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'assets', 'buttons'), help='folder with the six symbols (*.svg)')
    ap.add_argument('--no-anchors', action='store_true', help='keep the label places (testing)')
    args = ap.parse_args()
    art = vita_controls_art.build(args.buttons, None)
    art['IMAGE_XBOXCONTROLLERICON_CLASSIC'] = art['IMAGE_XBOXCONTROLLERICON_ADVANCED']

    src = open(args.src, 'rb').read()
    hdr = bytearray(src[:be(src, 0x0C)])
    assert hdr[:4] == b'rsb1' and be(hdr, 4) == 3, 'not a big-endian RSB v3'
    ngrp, gbeg, geach = be(hdr, 0x28), be(hdr, 0x2C), be(hdr, 0x30)
    xbeg, xeach = be(hdr, 0x58), be(hdr, 0x5C)
    man = Manifest(hdr)

    recs = man.records('|'.join(re.escape(k) for k in art))
    missing = set(art) - set(recs)
    assert not missing, f'not in this main.rsb: {sorted(missing)}'
    if not args.no_anchors:
        anchors = man.records(r'IMAGE_XBOXCONTROLLER(ADVANCED|CLASSIC)_(ADVANCED|CLASSIC)_[0-9]+')
        for ident, o in anchors.items():
            key = ident.split('_', 2)[2]
            if key in ANCHORS:
                man.set_y(o, ANCHORS[key])

    groups = []
    target = None
    for gi in range(ngrp):
        e = gbeg + gi * geach
        name = bytes(hdr[e:e + 128]).split(b'\0')[0].decode()
        w = [be(hdr, e + 128 + 4 * k) for k in range((geach - 128) // 4)]
        groups.append(dict(e=e, name=name, w=w, data=src[w[0]:w[0] + w[1]]))
        if name == GROUP:
            target = gi
    assert target is not None, GROUP
    G = groups[target]
    g = bytearray(G['data'])
    p1off, p1z, p1size = be(g, 0x28), be(g, 0x2C), be(g, 0x30)
    z = bytes(g[p1off:p1off + p1z])
    part = bytearray(zlib.decompressobj().decompress(z) if p1z != p1size else z)
    assert len(part) == p1size
    # texture index -> (offset, size) from the file list; atlas name -> index
    tex = {}
    for (p, typ, fname) in read_filelist(g, be(g, 0x4C), be(g, 0x48)):
        if typ == 1:
            li = be(g, p + 12)
            m = re.search(r'LOADINGTHREAD_720_(\d+)\.PTX$', fname)
            if m:
                tex[f'ATLASIMAGE_ATLAS_LOADINGTHREAD_720_{m.group(1)}'] = (li, be(g, p + 4), be(g, p + 8))
    for ident, img in art.items():
        ax, ay, aw, ah, parent = man.rect(recs[ident])
        assert (aw, ah) == img.size, (ident, (aw, ah), img.size)
        li, off, size = tex[parent]
        x = xbeg + (G['w'][18] + li) * xeach
        tw, th, pitch, fmt = (be(hdr, x + 4 * k) for k in range(4))
        assert fmt == 256, f'{parent}: texture format {fmt}, expected DXT5 (run rsb_vita_repack.py first)'
        buf = bytearray(part[off:off + size])
        paste_blocks(buf, pitch, tw, th, img, ax, ay)
        part[off:off + size] = buf
        print(f'{ident}: {aw}x{ah} at {ax},{ay} of {parent}')

    if p1z != p1size:
        zz = zlib.compress(bytes(part), 9)
        blob = zz + b'\0' * (align(len(zz), ALIGN) - len(zz))
    else:
        blob = bytes(part)
    put(g, 0x2C, len(blob))
    G['data'] = bytes(g[:p1off]) + blob
    put(hdr, G['e'] + 128 + 4 * 10, len(blob))

    order = sorted(range(ngrp), key=lambda i: groups[i]['w'][0])
    body = bytearray()
    for gi in order:
        data = groups[gi]['data']
        put(hdr, groups[gi]['e'] + 128, len(hdr) + len(body))
        put(hdr, groups[gi]['e'] + 128 + 4, len(data))
        body += data + b'\0' * (align(len(data), ALIGN) - len(data))
    open(args.dst, 'wb').write(bytes(hdr) + bytes(body))
    print(f'wrote {args.dst} ({(len(hdr) + len(body)) / 2 ** 20:.1f} MB)')


if __name__ == '__main__':
    main()
