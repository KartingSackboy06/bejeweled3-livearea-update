#!/usr/bin/env python3
"""PS Vita control art for Bejeweled 3: button glyphs, Controls-menu diagrams and scheme icons.

Everything here is drawn from code (hand-written SVG, rendered with rsvg-convert) plus the six button symbols of
assets/buttons (make_button_symbols.py). No game data is read and no image generator is used, so the
output is ours to ship. The sizes match the 360 images they replace (main.rsb, LoadingThread_720 atlases):

  IMAGE_XBOXBUTTONS_BEJEWELED3_{A,B,X,Y}   42x42   Cross, Circle, Square, Triangle
  IMAGE_XBOXBUTTONS_BEJEWELED3_{LEFT,RIGHT} 131x58 L, R
  IMAGE_XBOXCONTROLLERADVANCED_LAYOUT      796x357 "Blitz" scheme diagram
  IMAGE_XBOXCONTROLLERCLASSIC_LAYOUT       795x301 "Primary" scheme diagram
  IMAGE_XBOXCONTROLLERICON_{CLASSIC,ADVANCED} 100x204 (3 rows: idle, selected, pressed)

The diagrams' labels are drawn by the game at fixed places; the callout lines end where the 360 lines did
(left edge y 13/117/214/294, right edge y 6/70/... ), so the labels still meet them.

usage: vita_controls_art.py ../assets/buttons OUT_DIR [--preview]
"""
import argparse, io, os, re, subprocess, sys
import numpy as np
from PIL import Image, ImageFilter

MAGENTA = (181, 32, 115)
ORANGE = (247, 89, 0)
ORANGE_DARK = (140, 24, 0)
PLUM = (112, 0, 54)  # the dark glow and outline round the 360 controller
PS_COLOURS = {'cross': '#6F9FEA', 'circle': '#FF6666', 'square': '#FF69F8', 'triangle': '#40E2A0'}


def render(svg, w, h, ss=4):
    """Render SVG text at w x h (supersampled ss times, then Lanczos down)."""
    png = subprocess.run(['rsvg-convert', '-w', str(w * ss), '-h', str(h * ss)], input=svg.encode(),
                         capture_output=True, check=True).stdout
    im = Image.open(io.BytesIO(png)).convert('RGBA')
    return premul_resize(im, (w, h))


def premul_resize(im, size):
    a = np.asarray(im, np.float32) / 255
    a[..., :3] *= a[..., 3:4]
    big = [Image.fromarray(a[..., k]) for k in range(4)]
    out = np.stack([np.asarray(c.resize(size, Image.LANCZOS)) for c in big], -1)
    out = np.clip(out, 0, 1)
    rgb = np.where(out[..., 3:4] > 1e-4, out[..., :3] / np.maximum(out[..., 3:4], 1e-4), 0)
    return Image.fromarray((np.concatenate([np.clip(rgb, 0, 1), out[..., 3:4]], -1) * 255 + 0.5).astype(np.uint8))


def cut_symbol(pack, rel):
    """The symbol of a button file: every subpath but the outer shape (the one with the largest box), in the
    glyph's 64x64 space."""
    d = re.search(r' d="([^"]+)"', open(os.path.join(pack, rel)).read()).group(1)
    parts = [p for p in re.split(r'(?=M)', d) if p.strip()]

    def area(p):
        v = [float(t) for t in re.findall(r'-?[0-9.]+', p)]
        xs, ys = v[0::2], v[1::2]
        return (max(xs) - min(xs)) * (max(ys) - min(ys))
    outer = max(range(len(parts)), key=lambda i: area(parts[i]))
    return ' '.join(p for i, p in enumerate(parts) if i != outer)


def glow(mask, radius, colour, strength=1.0):
    """A soft halo of `colour` around the alpha `mask` (PIL L image)."""
    a = np.asarray(mask.filter(ImageFilter.GaussianBlur(radius)), np.float32) / 255
    a = np.clip(a * 2.2 * strength, 0, 1)
    out = np.zeros(a.shape + (4,), np.uint8)
    out[..., :3] = colour
    out[..., 3] = (a * 255).astype(np.uint8)
    return Image.fromarray(out)


# The symbol's size inside the disk, per button (they differ in how much of their disk they fill).
SYMBOL_SCALE = {'circle': 1.3, 'square': 1.0}


def face_glyph(pack, name, size=42):
    """Dark glossy Vita face button with its symbol in PlayStation colour, white rim, magenta glow."""
    sym = cut_symbol(pack, f'{name}.svg')
    col = PS_COLOURS[name]
    # The 360 glyph: disk radius ~12.8 of 42, a 1.2 px white rim, glow out to the edge.
    s = size / 42
    r = 12.9 * s
    c = size / 2
    k = (2 * r * SYMBOL_SCALE.get(name, 1.08)) / 48  # the disk is 48 wide; the symbol keeps its place inside it
    # As the 360 glyphs: a glossy disk in the button colour (light centre, dark rim), the symbol raised in a light
    # tint with a dark drop shadow, a soft top highlight, a thin white rim, a magenta glow.
    rgb = tuple(int(col[i:i + 2], 16) for i in (1, 3, 5))
    mix = lambda t, to: '#%02x%02x%02x' % tuple(int(a + (b - a) * t) for a, b in zip(rgb, to))
    light, mid, dark, rim = mix(0.05, (255, 255, 255)), mix(0.35, (0, 0, 0)), mix(0.65, (0, 0, 0)), mix(0.82, (0, 0, 0))
    glyph = f'<path d="{sym}" fill-rule="evenodd" stroke-width="2.2" stroke-linejoin="round"'
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="{size}" height="{size}" viewBox="0 0 {size} {size}">
  <defs>
    <radialGradient id="g" cx="0.5" cy="0.7" r="0.7">
      <stop offset="0" stop-color="{light}"/><stop offset="0.4" stop-color="{mid}"/>
      <stop offset="0.8" stop-color="{dark}"/><stop offset="1" stop-color="{rim}"/>
    </radialGradient>
    <linearGradient id="hl" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#ffffff" stop-opacity="0.6"/><stop offset="1" stop-color="#ffffff" stop-opacity="0.02"/>
    </linearGradient>
    <linearGradient id="sy" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="{mix(0.6, (255, 255, 255))}"/><stop offset="1" stop-color="{mix(0.1, (255, 255, 255))}"/>
    </linearGradient>
  </defs>
  <circle cx="{c}" cy="{c}" r="{r + 1.1 * s}" fill="#fff6fb"/>
  <circle cx="{c}" cy="{c}" r="{r}" fill="url(#g)"/>
  <g transform="translate({c + 0.6 * s} {c + 0.9 * s}) scale({k}) translate(-32 -32)">
    {glyph} fill="{rim}" stroke="{rim}" opacity="0.85"/>
  </g>
  <g transform="translate({c} {c}) scale({k}) translate(-32 -32)">
    {glyph} fill="url(#sy)" stroke="{dark}"/>
  </g>
  <ellipse cx="{c}" cy="{c - r * 0.5}" rx="{r * 0.68}" ry="{r * 0.38}" fill="url(#hl)"/>
</svg>'''
    btn = render(svg, size, size)
    mask = Image.new('L', (size, size), 0)
    from PIL import ImageDraw
    ImageDraw.Draw(mask).ellipse((c - r - 1, c - r - 1, c + r + 1, c + r + 1), 255)
    out = glow(mask, 3.2 * s, MAGENTA)
    out.alpha_composite(btn)
    return out


def select_glyph(w=96, h=42):
    """The Vita's SELECT button as a prompt glyph, the face glyphs' look (glossy dark body, white rim, magenta glow) as a capsule
    with the word on it (the game has no such picture: drawn on ImGui's layer, patches/select_glyph_png.h). The letters are Noto Sans
    Bold (SIL Open Font License), rendered into the picture."""
    s = h / 42
    bh = 25.8 * s  # the face glyphs' disk height
    bw = w - 2 * (h - bh) / 2
    x0, y0 = (w - bw) / 2, (h - bh) / 2
    r = bh / 2
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">
  <defs>
    <linearGradient id="g" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#5d5d68"/><stop offset="0.5" stop-color="#2e2e36"/><stop offset="1" stop-color="#17171c"/>
    </linearGradient>
    <linearGradient id="hl" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#ffffff" stop-opacity="0.45"/><stop offset="1" stop-color="#ffffff" stop-opacity="0.02"/>
    </linearGradient>
  </defs>
  <rect x="{x0 - 1.1 * s}" y="{y0 - 1.1 * s}" width="{bw + 2.2 * s}" height="{bh + 2.2 * s}" rx="{r + 1.1 * s}" fill="#fff6fb"/>
  <rect x="{x0}" y="{y0}" width="{bw}" height="{bh}" rx="{r}" fill="url(#g)"/>
  <rect x="{x0 + r * 0.5}" y="{y0 + 1.2 * s}" width="{bw - r}" height="{bh * 0.42}" rx="{bh * 0.21}" fill="url(#hl)"/>
  <text x="{w / 2}" y="{h / 2 + 4.6 * s}" text-anchor="middle" font-family="Noto Sans" font-weight="bold" font-size="{13 * s}"
        letter-spacing="{0.6 * s}" fill="#f2eef4">SELECT</text>
</svg>'''
    btn = render(svg, w, h)
    from PIL import ImageDraw
    mask = Image.new('L', (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle((x0 - 1, y0 - 1, x0 + bw + 1, y0 + bh + 1), r + 1, 255)
    out = glow(mask, 3.2 * s, MAGENTA)
    out.alpha_composite(btn)
    return out


def shoulder_glyph(pack, letter, w=131, h=58):
    """Vita shoulder button: a slim dark-silver tab with the letter."""
    sym = cut_symbol(pack, f'{letter.lower()}.svg')
    flip = letter == 'R'
    # The tab: flat bottom edge, rounded top corner on the outer side (as the Vita's L/R sit on the top corners).
    body = 'M8 46 L8 24 Q8 8 30 8 L112 8 Q123 8 123 19 L123 46 Q123 50 119 50 L12 50 Q8 50 8 46 Z'
    tr = f'translate({w} 0) scale(-1 1)' if flip else ''
    svg = f'''<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">
  <defs>
    <linearGradient id="b" x1="0" y1="0" x2="0" y2="1">
      <stop offset="0" stop-color="#f4f4f8"/><stop offset="0.45" stop-color="#c9c9d1"/>
      <stop offset="0.55" stop-color="#a9a9b3"/><stop offset="1" stop-color="#d8d8de"/>
    </linearGradient>
  </defs>
  <g transform="{tr}">
    <path d="{body}" fill="#5a5a64"/>
    <path d="{body}" fill="url(#b)" transform="translate(65.5 29) scale(0.955 0.9) translate(-65.5 -29)"/>
  </g>
  <g transform="translate({w / 2} {h / 2 + 0.5}) scale(1.05) translate(-32 -32)">
    <path d="{sym}" fill="#45454e" fill-rule="evenodd"/>
  </g>
</svg>'''
    return render(svg, w, h)


# ----------------------------------------------------------------------------------------------------------------
# The Vita (PCH-1000 proportions), in millimetres around its centre. Hand-measured from the console's published
# dimensions (182 x 83.5 mm, 5" 16:9 screen); details simplified.
BODY_W, BODY_H = 182.0, 83.5
PARTS = {  # PCH-2000, measured from its design drawing (front view), mm from the centre
    'dpad': (-72.3, -13.7),
    'lstick': (-67.3, 8.9),
    'ps': (-69.0, 23.0),
    'face': (74.8, -12.9),
    'rstick': (69.6, 8.9),
    'select': (67.1, 23.0),
    'start': (76.0, 23.0),
    'camera': (65.5, -26.0),
    'l': (-72.0, -37.5),
    'r': (72.0, -37.5),
}
FACE_OFF = {'triangle': (0, -7.8), 'circle': (7.8, 0), 'cross': (0, 7.8), 'square': (-7.8, 0)}


def capsule(x0, y0, w, h):
    """The console's outline: straight top and bottom, ends a little fuller than half circles."""
    r, k = h * 0.5, h * 0.5 * 0.60
    e = r * 1.02
    return (f'M{x0 + e} {y0} L{x0 + w - e} {y0} C{x0 + w - e + k} {y0} {x0 + w} {y0 + r - k} {x0 + w} {y0 + r} '
            f'C{x0 + w} {y0 + r + k} {x0 + w - e + k} {y0 + h} {x0 + w - e} {y0 + h} L{x0 + e} {y0 + h} '
            f'C{x0 + e - k} {y0 + h} {x0} {y0 + r + k} {x0} {y0 + r} C{x0} {y0 + r - k} {x0 + e - k} {y0} {x0 + e} {y0} Z')


def dpad_key(x, y, half, near, far):
    """One key of the D-pad (the upper one): rounded outside, pointed toward the centre."""
    return (f'M{x} {y - near} L{x - half} {y - near - half} L{x - half} {y - far + half * 0.6} '
            f'Q{x - half} {y - far} {x - half * 0.4} {y - far} L{x + half * 0.4} {y - far} '
            f'Q{x + half} {y - far} {x + half} {y - far + half * 0.6} L{x + half} {y - near - half} Z')


def vita_svg(pack, scale, cx, cy, w, h):
    """The console in the look of the 360 diagram's controller: pale silver plastic with soft light, dark rubber
    sticks, a dark D-pad, glossy buttons."""
    P = lambda x, y: (cx + x * scale, cy + y * scale)
    S = lambda v: v * scale
    bw, bh = S(BODY_W), S(BODY_H)
    x0, y0 = cx - bw / 2, cy - bh / 2
    shape = capsule(x0, y0, bw, bh)
    els = []
    defs = f"""<defs>
  <linearGradient id="front" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#e6e9ea"/><stop offset="0.12" stop-color="#d3d7d9"/>
    <stop offset="0.55" stop-color="#c3c8cb"/><stop offset="1" stop-color="#a9afb4"/>
  </linearGradient>
  <linearGradient id="sh" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#f4f6f6"/><stop offset="0.5" stop-color="#cfd4d6"/><stop offset="1" stop-color="#a4abb0"/>
  </linearGradient>
  <linearGradient id="screen" x1="0" y1="0" x2="1" y2="1">
    <stop offset="0" stop-color="#474d55"/><stop offset="0.45" stop-color="#23272c"/><stop offset="1" stop-color="#101215"/>
  </linearGradient>
  <linearGradient id="glare" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#ffffff" stop-opacity="0.34"/><stop offset="1" stop-color="#ffffff" stop-opacity="0.04"/>
  </linearGradient>
  <radialGradient id="stick" cx="0.45" cy="0.3" r="0.75">
    <stop offset="0" stop-color="#6d7377"/><stop offset="0.5" stop-color="#3b4043"/><stop offset="1" stop-color="#1d2022"/>
  </radialGradient>
  <radialGradient id="dimple" cx="0.5" cy="0.7" r="0.65">
    <stop offset="0" stop-color="#4d5256"/><stop offset="1" stop-color="#26292c"/>
  </radialGradient>
  <linearGradient id="key" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#6a7274"/><stop offset="1" stop-color="#33393b"/>
  </linearGradient>
  <linearGradient id="btn" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#565b60"/><stop offset="0.5" stop-color="#2b2e32"/><stop offset="1" stop-color="#17191b"/>
  </linearGradient>
  <linearGradient id="silver" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#f3f5f5"/><stop offset="1" stop-color="#9ea5aa"/>
  </linearGradient>
  <filter id="b1" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="{S(0.7)}"/></filter>
  <filter id="b3" x="-30%" y="-30%" width="160%" height="160%"><feGaussianBlur stdDeviation="{S(2.6)}"/></filter>
  <clipPath id="body"><path d="{shape}"/></clipPath>
</defs>"""
    els.append(f'<path d="{shape}" fill="url(#front)"/>')
    # light from above: soft dark round the lower edge and the ends, a light band under the top edge
    els.append(f'<g clip-path="url(#body)">'
               f'<path d="{shape}" fill="none" stroke="#5f676d" stroke-width="{S(5)}" opacity="0.55" filter="url(#b3)"/>'
               f'<path d="M{x0 + bh * 0.42} {y0 + S(2.4)} L{x0 + bw - bh * 0.42} {y0 + S(2.4)}" stroke="#ffffff" '
               f'stroke-width="{S(2.6)}" stroke-linecap="round" opacity="0.85" filter="url(#b1)"/></g>')
    # L / R: they lie in the console's outline on the top corners, set off by a seam
    for sgn in (-1, 1):
        xa, ya = P(sgn * 57.0, -41.75)
        xb, yb = P(sgn * 86.0, -19.0)
        xc, yc = P(sgn * 72.5, -35.5)
        out = P(sgn * 95.0, -45.0)
        els.append(f'<g clip-path="url(#body)"><path d="M{xa} {out[1]} L{out[0]} {out[1]} L{out[0]} {yb} L{xb} {yb} '
                   f'Q{xc} {yc} {xa} {ya} Z" fill="url(#sh)"/>'
                   f'<path d="M{xb} {yb} Q{xc} {yc} {xa} {ya}" fill="none" stroke="#6b7379" stroke-width="{S(0.7)}"/>'
                   f'<path d="M{xb} {yb + S(0.8)} Q{xc} {yc + S(0.8)} {xa} {ya + S(0.8)}" fill="none" '
                   f'stroke="#ffffff" stroke-width="{S(0.5)}" opacity="0.7"/></g>')
    els.append(f'<path d="{shape}" fill="none" stroke="#878f95" stroke-width="{S(0.6)}"/>')
    # the screen: black glass with a thin frame
    bx, by = P(-57.5, -35.0)
    els.append(f'<rect x="{bx}" y="{by}" width="{S(115)}" height="{S(68)}" rx="{S(2.6)}" fill="#17191c" '
               f'stroke="#7d858b" stroke-width="{S(0.6)}"/>')
    els.append(f'<path d="M{bx + S(2)} {by + S(68.6)} L{bx + S(113)} {by + S(68.6)}" stroke="#ffffff" '
               f'stroke-width="{S(0.6)}" opacity="0.7"/>')
    sx, sy = P(-54.8, -31.8)
    els.append(f'<rect x="{sx}" y="{sy}" width="{S(109.6)}" height="{S(61.6)}" fill="url(#screen)"/>')
    els.append(f'<path d="M{sx} {sy} H{sx + S(72)} L{sx + S(38)} {sy + S(61.6)} H{sx} Z" fill="url(#glare)"/>')

    def well(x, y, r):  # the hollow a part sits in: dark above, light below
        els.append(f'<circle cx="{x}" cy="{y - S(0.35)}" r="{r}" fill="#7c848a"/>')
        els.append(f'<circle cx="{x}" cy="{y + S(0.5)}" r="{r}" fill="#f2f4f4"/>')
        els.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="#aab1b6"/>')
    for k in ('lstick', 'rstick'):
        x, y = P(*PARTS[k])
        well(x, y, S(7.6))
        els.append(f'<circle cx="{x}" cy="{y + S(1.1)}" r="{S(6.0)}" fill="#2a2e31" opacity="0.6" filter="url(#b1)"/>')
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(5.8)}" fill="url(#stick)"/>')
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(3.9)}" fill="url(#dimple)"/>')
    x, y = P(*PARTS['dpad'])
    key = dpad_key(x, y, S(3.3), S(1.3), S(10.4))
    for ang in (0, 90, 180, 270):
        els.append(f'<path d="{key}" fill="#eef1f1" transform="translate(0 {S(0.6)}) rotate({ang} {x} {y})"/>')
    for ang, fill in ((0, '#656d70'), (90, '#4b5356'), (180, '#3a4144'), (270, '#4b5356')):
        els.append(f'<path d="{key}" fill="{fill}" stroke="#2a2f31" stroke-width="{S(0.45)}" '
                   f'transform="rotate({ang} {x} {y})"/>')
    fx, fy = PARTS['face']
    for n, (ox, oy) in FACE_OFF.items():
        x, y = P(fx + ox, fy + oy)
        r = S(3.9)
        k = (2 * r * {'circle': 1.0}.get(n, 1.1)) / 48
        els.append(f'<circle cx="{x}" cy="{y + S(0.6)}" r="{r + S(0.2)}" fill="#f4f6f6"/>')
        els.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="url(#btn)" stroke="#33383b" stroke-width="{S(0.3)}"/>')
        els.append(f'<g transform="translate({x} {y}) scale({k}) translate(-32 -32)">'
                   f'<path d="{cut_symbol(pack, n + ".svg")}" fill="{PS_COLOURS[n]}" fill-rule="evenodd"/></g>')
    # PS button, SELECT, START
    for k, r in (('ps', 3.9), ('select', 2.9), ('start', 2.9)):
        x, y = P(*PARTS[k])
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(r)}" fill="url(#silver)" stroke="#747c82" stroke-width="{S(0.5)}"/>')
    # front camera
    x, y = P(*PARTS['camera'])
    els.append(f'<circle cx="{x}" cy="{y}" r="{S(1.3)}" fill="#24282b" stroke="#8f969b" stroke-width="{S(0.4)}"/>')
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">'
            + defs + ''.join(els) + '</svg>')


def vita_icon_svg(scale, cx, cy, w, h, fill, outline, detail):
    """The console as a plain shape with a thick outline (scheme icons); screen, sticks, D-pad and buttons in a
    pale tone, so the scheme's name stays readable on it."""
    P = lambda x, y: (cx + x * scale, cy + y * scale)
    S = lambda v: v * scale
    shape = capsule(cx - S(BODY_W) / 2, cy - S(BODY_H) / 2, S(BODY_W), S(BODY_H))
    els = [f'<path d="{shape}" fill="{fill}"/>']
    for sgn in (-1, 1):  # seams of L / R
        (xa, ya), (xb, yb), (xc, yc) = P(sgn * 57, -40), P(sgn * 84, -19.0), P(sgn * 72.5, -34)
        els.append(f'<path d="M{xa} {ya} Q{xc} {yc} {xb} {yb}" fill="none" stroke="{detail}" stroke-width="1"/>')
    x, y = P(-55, -32)
    els.append(f'<rect x="{x}" y="{y}" width="{S(110)}" height="{S(64)}" rx="{S(2.5)}" fill="{detail}"/>')
    for k, r in (('lstick', 6.4), ('rstick', 6.4), ('ps', 2.6), ('select', 2.2), ('start', 2.2)):
        x, y = P(*PARTS[k])
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(r)}" fill="{detail}"/>')
    x, y = P(*PARTS['dpad'])
    a, b = S(2.9), S(9.4)
    els.append(f'<path d="M{x - a} {y - b} H{x + a} V{y - a} H{x + b} V{y + a} H{x + a} V{y + b} H{x - a} V{y + a} '
               f'H{x - b} V{y - a} H{x - a} Z" fill="{detail}"/>')
    for ox, oy in FACE_OFF.values():
        x, y = P(PARTS['face'][0] + ox * 0.88, PARTS['face'][1] + oy * 0.88)
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(3.5)}" fill="{detail}"/>')
    els.append(f'<path d="{shape}" fill="none" stroke="{outline}" stroke-width="2"/>')
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">'
            + ''.join(els) + '</svg>')


def layout(pack, advanced):
    """The Controls-menu diagram: the Vita, a magenta glow, orange callouts to the game's label rows."""
    w, h = (796, 357) if advanced else (795, 301)
    scale, cx, cy = 2.2, w / 2, (163 if advanced else 150)
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    vita = render(vita_svg(pack, scale, cx, cy, w, h), w, h, ss=2)
    out.alpha_composite(glow(vita.getchannel('A'), 7, PLUM, 0.9))
    out.alpha_composite(vita)

    def P(name, dx=0.0, dy=0.0):
        x, y = PARTS[name]
        return cx + (x + dx) * scale, cy + (y + dy) * scale
    bottom = cy + BODY_H / 2 * scale
    L, R = 5, w - 5
    fx, fy = PARTS['face']
    fp = lambda n: (cx + (fx + FACE_OFF[n][0]) * scale, cy + (fy + FACE_OFF[n][1]) * scale)
    under1, under2 = bottom + 12, bottom + 32
    # Label rows (y of the line at the image edge) as rsb_vita_controls.py moves the labels: left Hint, Move, Swap,
    # Restart; right Zen Options, [Swap Left, Up, Right, Down | Select], Pause. Ordered so no two lines cross.
    lrow = (13, 117, 214, 294)
    routes = [  # (polyline from the label's edge point to the part, ring radius at the end or 0 for a dot)
        ([(L, lrow[0]), (150, lrow[0]), P('l')], 0),                                          # Hint: L
        ([(L, lrow[1]), (150, lrow[1]), P('dpad')], 0),                                       # Move: d-pad ...
        ([(150, lrow[1]), P('lstick')], 0),                                                   # ... and left stick
        ([(L, lrow[2]), (140, lrow[2]), (140 + under1 - lrow[2], under1), (P('rstick')[0] - 60, under1), P('rstick')], 0),
        ([(L, lrow[3]), (P('select')[0], lrow[3] if lrow[3] > under2 else under2), P('select')], 0),  # Restart
    ]
    face_r = 4.2 * scale + 4
    if advanced:
        rrow = (6, 70, 137, 211, 278, 350)
        routes += [
            ([(R, rrow[0]), (610, rrow[0]), P('r')], 0),                                     # Zen Options: R
            ([(R, rrow[1]), (590, rrow[1]), (fp('square')[0], fp('square')[1] - 34), fp('square')], face_r),
            ([(R, rrow[2]), (650, rrow[2]), (fp('triangle')[0] + 40, fp('triangle')[1] - 16), fp('triangle')], face_r),
            ([(R, rrow[3]), (670, rrow[3]), fp('circle')], face_r),
            ([(R, rrow[4]), (650, rrow[4]), fp('cross')], face_r),
            ([(R, rrow[5]), (630, rrow[5]), P('start')], 0),                                 # Pause: START
        ]
    else:
        rrow = (6, 137, 258)
        routes += [
            ([(R, rrow[0]), (610, rrow[0]), P('r')], 0),
            ([(R, rrow[1]), (640, rrow[1]), fp('cross')], face_r),                           # Select: Cross
            ([(R, rrow[2]), (630, rrow[2]), P('start')], 0),
        ]
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">']
    for pts, ring in routes:
        pts = list(pts)
        if ring:  # stop at the ring
            (x0, y0), (x1, y1) = pts[-2], pts[-1]
            dist = ((x1 - x0) ** 2 + (y1 - y0) ** 2) ** 0.5
            pts[-1] = (x1 - (x1 - x0) * ring / dist, y1 - (y1 - y0) * ring / dist)
        d = 'M' + ' L'.join(f'{x:.1f} {y:.1f}' for x, y in pts)
        svg.append(f'<path d="{d}" fill="none" stroke="rgb{ORANGE_DARK}" stroke-width="6" stroke-linejoin="round" stroke-linecap="round"/>')
        svg.append(f'<path d="{d}" fill="none" stroke="rgb{ORANGE}" stroke-width="3.4" stroke-linejoin="round" stroke-linecap="round"/>')
    for pts, ring in routes:
        x, y = pts[-1]
        if ring:
            svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{ring:.1f}" fill="none" stroke="rgb{ORANGE_DARK}" stroke-width="6"/>')
            svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{ring:.1f}" fill="none" stroke="rgb{ORANGE}" stroke-width="3.4"/>')
        else:
            svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="6.5" fill="rgb{ORANGE}" stroke="rgb{ORANGE_DARK}" stroke-width="1.4"/>')
    svg.append('</svg>')
    out.alpha_composite(render(''.join(svg), w, h, ss=2))
    return out


def scheme_icon(pack):
    """100x204, 3 rows of 100x68: half see-through grey (not chosen), white (chosen), white (pressed). The game writes the
    scheme name over it."""
    out = Image.new('RGBA', (100, 204), (0, 0, 0, 0))
    for i, (fill, outline, detail, shadow) in enumerate((
            ('#b2b2b2', '#000000', '#8a8a8a', False),
            ('#ffffff', '#6e0038', '#dcc3d3', True), ('#ffffff', '#6e0038', '#dcc3d3', True))):
        im = render(vita_icon_svg(0.495, 50, 33, 100, 68, fill, outline, detail), 100, 68)
        row = Image.new('RGBA', (100, 68), (0, 0, 0, 0))
        if shadow:  # falls a little below the shape, as on the 360 icons
            row.alpha_composite(glow(im.getchannel('A'), 1.8, PLUM, 0.45), (0, 2))
        else:
            im.putalpha(im.getchannel('A').point(lambda v: v * 130 // 255))
        row.alpha_composite(im)
        out.alpha_composite(row, (0, 68 * i))
    return out


def build(pack, out_dir=None):
    if out_dir:
        os.makedirs(out_dir, exist_ok=True)
    files = {
        'IMAGE_XBOXBUTTONS_BEJEWELED3_A': face_glyph(pack, 'cross'),
        'IMAGE_XBOXBUTTONS_BEJEWELED3_B': face_glyph(pack, 'circle'),
        'IMAGE_XBOXBUTTONS_BEJEWELED3_X': face_glyph(pack, 'square'),
        'IMAGE_XBOXBUTTONS_BEJEWELED3_Y': face_glyph(pack, 'triangle'),
        'IMAGE_XBOXBUTTONS_BEJEWELED3_LEFT': shoulder_glyph(pack, 'L'),
        'IMAGE_XBOXBUTTONS_BEJEWELED3_RIGHT': shoulder_glyph(pack, 'R'),
        'IMAGE_XBOXCONTROLLERADVANCED_LAYOUT': layout(pack, True),
        'IMAGE_XBOXCONTROLLERCLASSIC_LAYOUT': layout(pack, False),
        'IMAGE_XBOXCONTROLLERICON_ADVANCED': scheme_icon(pack),
    }
    if out_dir:
        for k, im in files.items():
            im.save(os.path.join(out_dir, k + '.png'))
    return files


def select_header(path):
    """Write the SELECT glyph as a PNG byte array (patches/select_glyph_png.h)."""
    b = io.BytesIO()
    select_glyph().save(b, 'PNG', optimize=True)
    d = b.getvalue()
    lines = ['// The SELECT prompt glyph (96 x 42 PNG): our own art, tools/vita_controls_art.py select_glyph() (letters Noto Sans Bold, SIL OFL).',
             '// Made by: tools/vita_controls_art.py --select-header patches/select_glyph_png.h. Drawn on ImGui\'s layer (ach_icons_block.cpp).',
             'static const unsigned char kBj3SelectGlyphPng[] = {']
    lines += ['  ' + ', '.join(f'0x{x:02x}' for x in d[i:i + 24]) + ',' for i in range(0, len(d), 24)]
    open(path, 'w').write('\n'.join(lines + ['};']) + '\n')


def main():
    if len(sys.argv) == 3 and sys.argv[1] == '--select-header':
        return select_header(sys.argv[2])
    ap = argparse.ArgumentParser()
    ap.add_argument('pack', help='folder with the six symbols (assets/buttons)')
    ap.add_argument('out')
    ap.add_argument('--preview', action='store_true', help='also write preview.png on the Controls dialog colour')
    a = ap.parse_args()
    files = build(a.pack, a.out)
    if a.preview:
        W = 800 + 20
        H = 357 + 301 + 230
        o = Image.new('RGBA', (W, H), (250, 170, 110, 255))
        o.alpha_composite(files['IMAGE_XBOXCONTROLLERADVANCED_LAYOUT'], (0, 0))
        o.alpha_composite(files['IMAGE_XBOXCONTROLLERCLASSIC_LAYOUT'], (0, 362))
        x = 0
        for k in ('A', 'B', 'X', 'Y'):
            g = files['IMAGE_XBOXBUTTONS_BEJEWELED3_' + k]
            o.alpha_composite(g, (x, 670)); o.alpha_composite(g.resize((84, 84), Image.LANCZOS), (x, 720)); x += 90
        o.alpha_composite(files['IMAGE_XBOXBUTTONS_BEJEWELED3_LEFT'], (x, 670))
        o.alpha_composite(files['IMAGE_XBOXBUTTONS_BEJEWELED3_RIGHT'], (x, 740)); x += 140
        o.alpha_composite(files['IMAGE_XBOXCONTROLLERICON_ADVANCED'], (x, 670))
        o.save(os.path.join(a.out, 'preview.png'))


if __name__ == '__main__':
    main()
