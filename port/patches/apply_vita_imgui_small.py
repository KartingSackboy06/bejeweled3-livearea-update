#!/usr/bin/env python3
"""Vita: a smaller ImGui font atlas for the in-game menu.

The menu font (game_menu.cpp, AddGameMenuFonts) is baked at four sizes (the 720-line and the 1080-line ones) with 2x
horizontal oversampling. The atlas is kept three times in the host heap (ImGui's Alpha8 and RGBA32 pixels, and the
overlay's RGBA copy until it is first drawn): 9.5 + 4 MB of the Vita's 80 MB heap (tracer, 2026-12-16). The Vita's
screen has 544 lines: the 720-line sizes only (the 1080-line fonts are the 720 ones, as for Japanese and Chinese),
no oversampling. Other platforms keep the original code. Idempotent; unchanged files are not rewritten.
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


edit('app/src/game_menu.cpp', [
    ('    g_cjk_sizes_once = lang >= 8;\n',
     '    g_cjk_sizes_once = lang >= 8;\n'
     '#if defined(__vita__)\n'
     '    g_cjk_sizes_once = true;  // 544 lines: the 720-line sizes only (port/patches/apply_vita_imgui_small.py)\n'
     '#endif\n'),
    ('  config.OversampleH = 2;\n  config.OversampleV = 1;\n  const void* data = nullptr;\n',
     '  config.OversampleH = 2;\n  config.OversampleV = 1;\n'
     '#if defined(__vita__)\n'
     '  config.OversampleH = 1;  // host-heap budget (port/patches/apply_vita_imgui_small.py)\n'
     '#endif\n'
     '  const void* data = nullptr;\n'),
])
