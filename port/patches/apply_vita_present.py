#!/usr/bin/env python3
"""Vita: the game's frame presented pixel for pixel.

The frame is 960x540 (render scale 3/4 of 1280x720), the screen 960x544. Renut's FitFrame makes the frame cover the
output: it trimmed 0.74 % of the width and scaled the rest by 544/540 on both axes, so every pixel of every frame was
resampled by a non-integer factor (the "blurry and jagged" image; trace 2026-12-16: present scale 0.9926 x 1.0).
On the Vita a frame that fits the output within 16 pixels per axis is drawn 1:1, centred (2 black lines above and
below), its texels on the screen's pixels: no filtering at all. Other sizes and platforms keep FitFrame's cover.
Idempotent; unchanged files are not rewritten.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs):
    p = root / rel
    s = orig = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    if s != orig:
        p.write_text(s)
        print('patched', rel)


edit('app/src/renut_engine/gpu/backend/present.cpp', [
    ('  if (src_w == 0 || src_h == 0 || out_w == 0 || out_h == 0)\n    return fit;\n  const float out_aspect',
     '  if (src_w == 0 || src_h == 0 || out_w == 0 || out_h == 0)\n    return fit;\n'
     '#if defined(__vita__)\n'
     '  // bejeweled3-vita: a frame within 16 pixels of the screen is shown 1:1, centred on whole pixels (no resampling;\n'
     '  // port/patches/apply_vita_present.py).\n'
     '  if (src_w <= out_w && src_h <= out_h && out_w - src_w <= 16 && out_h - src_h <= 16) {\n'
     '    fit.viewport = plume::RenderViewport(float((out_w - src_w) / 2), float((out_h - src_h) / 2), float(src_w),\n'
     '                                         float(src_h));\n'
     '    return fit;\n'
     '  }\n'
     '#endif\n'
     '  const float out_aspect'),
])
