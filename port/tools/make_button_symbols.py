#!/usr/bin/env python3
"""The six button symbols of the controls art (assets/buttons/*.svg): plain polygons drawn here, in a 64x64 space. The first
subpath is the button's outline (vita_controls_art.py drops it), the others are the symbol. Usage: make_button_symbols.py <folder>"""
import math, pathlib, sys

out = pathlib.Path(sys.argv[1]); out.mkdir(parents=True, exist_ok=True)
C = 32.0


def poly(pts):
    return 'M' + ' L'.join(f'{x:.2f} {y:.2f}' for x, y in pts) + ' Z'


def ring(r, n=48, back=False):
    p = [(C + r * math.cos(2 * math.pi * i / n), C + r * math.sin(2 * math.pi * i / n)) for i in range(n)]
    return poly(p[::-1] if back else p)


def rect(x0, y0, x1, y1, back=False):
    p = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
    return poly(p[::-1] if back else p)


def triangle(r, back=False):
    p = [(C + r * math.cos(math.radians(a)), C + 2.5 + r * math.sin(math.radians(a))) for a in (-90, 30, 150)]
    return poly(p[::-1] if back else p)


def cross(half, w):
    h, p = w / 2, []
    for x, y in ((-h, -half), (h, -half), (h, -h), (half, -h), (half, h), (h, h), (h, half), (-h, half), (-h, h), (-half, h), (-half, -h), (-h, -h)):
        p.append((C + (x - y) * math.sqrt(0.5), C + (x + y) * math.sqrt(0.5)))
    return poly(p)


def bowl(x, y0, y1, r, n=14, back=False):  # the round part of an R: from (x, y0) round to (x, y1)
    cy, p = (y0 + y1) / 2, [(x - 6, y0)]
    p += [(x + r * math.sin(math.pi * i / n), cy - (y1 - y0) / 2 * math.cos(math.pi * i / n)) for i in range(n + 1)] + [(x - 6, y1)]
    return poly(p[::-1] if back else p)


symbols = {
    'cross': [cross(16.5, 4.6)],
    'circle': [ring(14.5), ring(10.0, back=True)],
    'square': [rect(19.5, 19.5, 44.5, 44.5), rect(24, 24, 40, 40, True)],
    'triangle': [triangle(17.5), triangle(9.3, True)],
    'l': [poly([(24, 18), (29.4, 18), (29.4, 41.2), (41, 41.2), (41, 46), (24, 46)])],
    'r': [rect(22, 18, 27.4, 46), bowl(33.4, 18, 34.5, 8.3), bowl(33.4, 22.6, 29.9, 3.4, back=True),
          poly([(29.9, 34.5), (35.9, 34.5), (43.2, 46), (36.8, 46)])],
}
for name, parts in symbols.items():
    d = ' '.join([ring(28)] + parts)
    (out / f'{name}.svg').write_text(f'<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64"><path fill="#ffffff" d="{d}"/></svg>\n')
print('written:', ' '.join(symbols))
