#!/usr/bin/env python3
"""PS Vita control art for Bejeweled 3: button glyphs, Controls-menu diagrams and scheme icons.

Everything here is drawn from code (hand-written SVG, rendered with rsvg-convert) plus the button symbol shapes of
Kenney's "Input Prompts" pack (CC0, www.kenney.nl). No game data is read and no image generator is used, so the
output is ours to ship. The sizes match the 360 images they replace (main.rsb, LoadingThread_720 atlases):

  IMAGE_XBOXBUTTONS_BEJEWELED3_{A,B,X,Y}   42x42   Cross, Circle, Square, Triangle
  IMAGE_XBOXBUTTONS_BEJEWELED3_{LEFT,RIGHT} 131x58 L, R
  IMAGE_XBOXCONTROLLERADVANCED_LAYOUT      796x357 "Blitz" scheme diagram
  IMAGE_XBOXCONTROLLERCLASSIC_LAYOUT       795x301 "Primary" scheme diagram
  IMAGE_XBOXCONTROLLERICON_{CLASSIC,ADVANCED} 100x204 (3 rows: idle, selected, pressed)

The diagrams' labels are drawn by the game at fixed places; the callout lines end where the 360 lines did
(left edge y 13/117/214/294, right edge y 6/70/... ), so the labels still meet them.

usage: vita_controls_art.py KENNEY_PACK_DIR OUT_DIR [--preview]
"""
import argparse, io, os, re, subprocess, sys
import numpy as np
from PIL import Image, ImageFilter

MAGENTA = (181, 32, 115)
ORANGE = (247, 89, 0)
ORANGE_DARK = (176, 52, 0)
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


def kenney_symbol(pack, rel):
    """The cut-out symbol of a Kenney glyph: every subpath but the outer shape (the one with the largest box), in the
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


# The symbol's size inside the disk, per button (Kenney's symbols differ in how much of their disk they fill).
SYMBOL_SCALE = {'circle': 1.3, 'square': 1.0}


def face_glyph(pack, name, size=42):
    """Dark glossy Vita face button with Kenney's symbol in PlayStation colour, white rim, magenta glow."""
    sym = kenney_symbol(pack, f'PlayStation Series/Vector/playstation_button_{name}.svg')
    col = PS_COLOURS[name]
    # The 360 glyph: disk radius ~12.8 of 42, a 1.2 px white rim, glow out to the edge.
    s = size / 42
    r = 12.9 * s
    c = size / 2
    k = (2 * r * SYMBOL_SCALE.get(name, 1.08)) / 48  # Kenney's disk is 48 wide; the symbol keeps its place inside it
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


def shoulder_glyph(pack, letter, w=131, h=58):
    """Vita shoulder button: a slim dark-silver tab with the letter (Kenney's L/R letter shape)."""
    sym = kenney_symbol(pack, f'Nintendo Switch/Vector/switch_button_{letter.lower()}.svg')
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


def vita_svg(pack, scale, cx, cy, w, h, flat=None):
    """The console as SVG. flat=(fill, outline) draws a one-colour silhouette with cut-outs (scheme icons)."""
    def P(x, y):
        return cx + x * scale, cy + y * scale
    bw, bh = BODY_W * scale, BODY_H * scale
    x0, y0 = cx - bw / 2, cy - bh / 2
    rx, ry = bh * 0.5, bh * 0.5
    els = []
    shoulder = lambda sx: (f'<rect x="{P(sx - 15, 0)[0]}" y="{y0 - 2.2 * scale}" width="{30 * scale}" '
                           f'height="{8 * scale}" rx="{3 * scale}"')
    if flat:
        fill, outline = flat
        els.append(shoulder(-68) + f' fill="{fill}" stroke="{outline}" stroke-width="{1.6 * scale}"/>')
        els.append(shoulder(68) + f' fill="{fill}" stroke="{outline}" stroke-width="{1.6 * scale}"/>')
        els.append(f'<rect x="{x0}" y="{y0}" width="{bw}" height="{bh}" rx="{rx}" ry="{ry}" fill="{fill}" '
                   f'stroke="{outline}" stroke-width="{1.6 * scale}"/>')
        hole = outline
        sx0, sy0 = P(-55, -31.5)
        els.append(f'<rect x="{sx0}" y="{sy0}" width="{110 * scale}" height="{62 * scale}" rx="{3 * scale}" fill="{hole}"/>')
        for k in ('lstick', 'rstick'):
            x, y = P(*PARTS[k]); els.append(f'<circle cx="{x}" cy="{y}" r="{7.5 * scale}" fill="{hole}"/>')
        x, y = P(*PARTS['dpad'])
        els.append(f'<path d="M{x - 3.4 * scale} {y - 10 * scale} h{6.8 * scale} v{6.6 * scale} h{6.6 * scale} '
                   f'v{6.8 * scale} h{-6.6 * scale} v{6.6 * scale} h{-6.8 * scale} v{-6.6 * scale} h{-6.6 * scale} '
                   f'v{-6.8 * scale} h{6.6 * scale} z" fill="{hole}"/>')
        fx, fy = PARTS['face']
        for n, (ox, oy) in FACE_OFF.items():
            x, y = P(fx + ox, fy + oy); els.append(f'<circle cx="{x}" cy="{y}" r="{4.2 * scale}" fill="{hole}"/>')
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">'
                + ''.join(els) + '</svg>')
    # PCH-2000 (black), after its design drawing: capsule body, a glass panel over the full height in the middle
    # (the screen in it), D-pad over the left stick over the PS button, face buttons over the right stick over
    # SELECT / START, front camera above the face buttons, speaker slits in the bottom corners, L / R on the top
    # corners.
    defs = """<defs>
  <linearGradient id="rim" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#8d8e96"/><stop offset="0.5" stop-color="#3c3d44"/><stop offset="1" stop-color="#1c1c20"/>
  </linearGradient>
  <linearGradient id="front" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#34353c"/><stop offset="0.25" stop-color="#1a1b20"/><stop offset="1" stop-color="#0d0d10"/>
  </linearGradient>
  <linearGradient id="panel" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#2a2b32"/><stop offset="0.2" stop-color="#121317"/><stop offset="1" stop-color="#08080a"/>
  </linearGradient>
  <linearGradient id="gloss" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#ffffff" stop-opacity="0.18"/><stop offset="1" stop-color="#ffffff" stop-opacity="0"/>
  </linearGradient>
  <linearGradient id="screen" x1="0" y1="0" x2="1" y2="1">
    <stop offset="0" stop-color="#1d2238"/><stop offset="0.55" stop-color="#0c0e17"/><stop offset="1" stop-color="#050508"/>
  </linearGradient>
  <linearGradient id="glare" x1="0" y1="0" x2="1" y2="1">
    <stop offset="0" stop-color="#ffffff" stop-opacity="0.13"/><stop offset="0.42" stop-color="#ffffff" stop-opacity="0.04"/>
    <stop offset="0.43" stop-color="#ffffff" stop-opacity="0"/>
  </linearGradient>
  <radialGradient id="well" cx="0.5" cy="0.5" r="0.5">
    <stop offset="0.66" stop-color="#050506"/><stop offset="0.84" stop-color="#26272d"/><stop offset="1" stop-color="#6c6d76"/>
  </radialGradient>
  <radialGradient id="stick" cx="0.45" cy="0.38" r="0.65">
    <stop offset="0" stop-color="#4a4b53"/><stop offset="0.6" stop-color="#25262b"/><stop offset="1" stop-color="#121215"/>
  </radialGradient>
  <radialGradient id="dimple" cx="0.5" cy="0.6" r="0.55">
    <stop offset="0" stop-color="#16161a"/><stop offset="1" stop-color="#34353c"/>
  </radialGradient>
  <radialGradient id="btn" cx="0.5" cy="0.32" r="0.72">
    <stop offset="0" stop-color="#4b4c55"/><stop offset="0.65" stop-color="#1c1d22"/><stop offset="1" stop-color="#08080a"/>
  </radialGradient>
  <linearGradient id="sh" x1="0" y1="0" x2="0" y2="1">
    <stop offset="0" stop-color="#9a9ba3"/><stop offset="1" stop-color="#3a3b42"/>
  </linearGradient>
  <clipPath id="body"><rect {body}/></clipPath>
</defs>"""
    S = lambda v: v * scale
    body = f'x="{x0}" y="{y0}" width="{bw}" height="{bh}" rx="{rx}" ry="{ry}"'
    defs = defs.replace('{body}', body)
    els.append(f'<rect {body} fill="url(#rim)"/>')
    inset = S(0.9)
    els.append(f'<rect x="{x0 + inset}" y="{y0 + inset}" width="{bw - 2 * inset}" height="{bh - 2 * inset}" '
               f'rx="{rx - inset}" ry="{ry - inset}" fill="url(#front)"/>')
    # L / R: the top corners, set off by a seam (lighter, as the buttons' faces)
    for sgn in (-1, 1):
        xa, ya = P(sgn * 59.0, -40.0)
        xb, yb = P(sgn * 81.5, -24.0)
        xc, yc = P(sgn * 72.0, -34.5)
        corner = P(sgn * 91.0, -41.75)
        els.append(f'<g clip-path="url(#body)"><path d="M{xa} {y0 - 2} L{corner[0]} {y0 - 2} L{corner[0]} {yb} '
                   f'L{xb} {yb} Q{xc} {yc} {xa} {ya} Z" fill="url(#sh)" opacity="0.9"/>'
                   f'<path d="M{xb} {yb} Q{xc} {yc} {xa} {ya}" fill="none" stroke="#0a0a0c" stroke-width="1.2"/></g>')
    # glass panel over the full height, the screen in it
    px0, py0 = P(-59.0, -41.75)
    els.append(f'<g clip-path="url(#body)"><rect x="{px0}" y="{py0}" width="{S(120.0)}" height="{bh}" '
               f'fill="url(#panel)"/><line x1="{px0}" y1="{py0}" x2="{px0}" y2="{py0 + bh}" stroke="#55565e" '
               f'stroke-width="0.9"/><line x1="{px0 + S(120)}" y1="{py0}" x2="{px0 + S(120)}" y2="{py0 + bh}" '
               f'stroke="#55565e" stroke-width="0.9"/></g>')
    els.append(f'<g clip-path="url(#body)"><rect x="{x0}" y="{y0}" width="{bw}" height="{bh * 0.4}" '
               f'fill="url(#gloss)"/></g>')
    sx0, sy0 = P(-53.4, -33.2)
    els.append(f'<rect x="{sx0}" y="{sy0}" width="{S(108.8)}" height="{S(61.8)}" fill="url(#screen)" '
               f'stroke="#030304" stroke-width="1.5"/>')
    els.append(f'<rect x="{sx0}" y="{sy0}" width="{S(108.8)}" height="{S(61.8)}" fill="url(#glare)"/>')
    # speaker slits in the bottom corners
    for sgn in (-1, 1):
        for i, off in enumerate((0.0, 1.6, 3.2)):
            xa, ya = P(sgn * (60.5 + off * 0.3), 37.5 - off * 0.2)
            xb, yb = P(sgn * (78.5 - off * 0.8), 29.5 - off * 0.5)
            xc, yc = P(sgn * (72.0), 36.5 - off * 0.6)
            els.append(f'<path d="M{xa} {ya} Q{xc} {yc} {xb} {yb}" fill="none" stroke="#050506" '
                       f'stroke-width="{S(0.55)}" stroke-linecap="round"/>')
    # front camera
    x, y = P(*PARTS['camera'])
    els.append(f'<circle cx="{x}" cy="{y}" r="{S(2.0)}" fill="#24252b" stroke="#55565e" stroke-width="0.8"/>')
    els.append(f'<circle cx="{x}" cy="{y}" r="{S(0.9)}" fill="#0d1a3a"/>')
    # sticks: ringed wells, small concave caps
    for k in ('lstick', 'rstick'):
        x, y = P(*PARTS[k])
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(7.0)}" fill="url(#well)"/>')
        els.append(f'<circle cx="{x}" cy="{y + S(0.3)}" r="{S(4.9)}" fill="url(#stick)" stroke="#08080a" stroke-width="0.8"/>')
        els.append(f'<circle cx="{x}" cy="{y + S(0.3)}" r="{S(3.2)}" fill="url(#dimple)"/>')
    # D-pad: four separate rounded keys, pointed toward the centre
    x, y = P(*PARTS['dpad'])
    W_, far, near = S(6.4), S(10.6), S(2.4)
    for ang in (0, 90, 180, 270):
        r_ = W_ / 2
        d = (f'M{x} {y - near} L{x - r_} {y - near - r_} L{x - r_} {y - far + r_} '
             f'Q{x - r_} {y - far} {x} {y - far} Q{x + r_} {y - far} {x + r_} {y - far + r_} '
             f'L{x + r_} {y - near - r_} Z')
        els.append(f'<path d="{d}" fill="url(#btn)" stroke="#7a7b84" stroke-width="0.9" stroke-linejoin="round" '
                   f'transform="rotate({ang} {x} {y})"/>')
    # face buttons (black, coloured symbols)
    fx, fy = PARTS['face']
    for n, (ox, oy) in FACE_OFF.items():
        x, y = P(fx + ox, fy + oy)
        r = S(3.7)
        sym = kenney_symbol(pack, f'PlayStation Series/Vector/playstation_button_{n}.svg')
        k = (2 * r * {'circle': 0.85}.get(n, 1.0)) / 48
        els.append(f'<circle cx="{x}" cy="{y}" r="{r + S(0.5)}" fill="#5f6068"/>')
        els.append(f'<circle cx="{x}" cy="{y}" r="{r}" fill="url(#btn)"/>')
        els.append(f'<g transform="translate({x} {y}) scale({k}) translate(-32 -32)"><path d="{sym}" '
                   f'fill="{PS_COLOURS[n]}" fill-rule="evenodd"/></g>')
    # PS button, SELECT, START: round
    for k, r in (('ps', 4.3), ('select', 3.3), ('start', 3.3)):
        x, y = P(*PARTS[k])
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(r)}" fill="#5f6068"/>')
        els.append(f'<circle cx="{x}" cy="{y}" r="{S(r - 0.5)}" fill="url(#btn)"/>')
    return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="0 0 {w} {h}">'
            + defs + ''.join(els) + '</svg>')


def layout(pack, advanced):
    """The Controls-menu diagram: the Vita, a magenta glow, orange callouts to the game's label rows."""
    w, h = (796, 357) if advanced else (795, 301)
    scale, cx, cy = 2.2, w / 2, (163 if advanced else 150)
    out = Image.new('RGBA', (w, h), (0, 0, 0, 0))
    vita = render(vita_svg(pack, scale, cx, cy, w, h), w, h, ss=2)
    out.alpha_composite(glow(vita.getchannel('A'), 7, MAGENTA, 0.9))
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
        svg.append(f'<path d="{d}" fill="none" stroke="rgb{ORANGE_DARK}" stroke-width="5.2" stroke-linejoin="round" stroke-linecap="round"/>')
        svg.append(f'<path d="{d}" fill="none" stroke="rgb{ORANGE}" stroke-width="3.4" stroke-linejoin="round" stroke-linecap="round"/>')
    for pts, ring in routes:
        x, y = pts[-1]
        if ring:
            svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{ring:.1f}" fill="none" stroke="rgb{ORANGE_DARK}" stroke-width="5.2"/>')
            svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="{ring:.1f}" fill="none" stroke="rgb{ORANGE}" stroke-width="3.4"/>')
        else:
            svg.append(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="6.5" fill="rgb{ORANGE}" stroke="rgb{ORANGE_DARK}" stroke-width="1.4"/>')
    svg.append('</svg>')
    out.alpha_composite(render(''.join(svg), w, h, ss=2))
    return out


def scheme_icon(pack):
    """100x204, 3 rows of 100x68: dim (not chosen), white (chosen), white (pressed). The game writes the scheme name
    over it."""
    rows = []
    for fill, outline in (('#7a6f86', '#5a3a58'), ('#ffffff', '#c98ab0'), ('#ffffff', '#c98ab0')):
        svg = vita_svg(pack, 0.5, 50, 36, 100, 68, flat=(fill, outline))
        im = render(svg, 100, 68)
        g = glow(im.getchannel('A'), 2.0, MAGENTA, 0.7)
        g.alpha_composite(im)
        rows.append(g)
    out = Image.new('RGBA', (100, 204), (0, 0, 0, 0))
    for i, r in enumerate(rows):
        out.alpha_composite(r, (0, 68 * i))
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


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('pack', help="Kenney 'Input Prompts' folder (unzipped)")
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
