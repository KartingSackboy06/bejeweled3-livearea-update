#!/usr/bin/env python3
"""The PopCap intro movie on the hardware decoder while the game loads (intro_movie.cpp), and the game's own movie
player refused. Needs intro_vita.mp4 (port/tools/intro_vita.py) next to main.rsb; off: nointro.txt. After apply_vita_intro_skip
and apply_vita_sound. Usage: apply_vita_intro_movie.py <bj3vita tree>   (idempotent)"""
import pathlib
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
here = pathlib.Path(__file__).resolve().parent
MARK = 'apply_vita_intro_movie.py'


def put(p, s):
    if not p.exists() or p.read_text() != s:
        p.write_text(s)
        print('intro movie:', p.name)


def edit(p, pairs, mark=MARK):
    s = p.read_text()
    if mark in s:
        return
    for a, b in pairs:
        assert s.count(a) == 1, (p.name, a[:60], s.count(a))
        s = s.replace(a, b)
    put(p, s)


put(root / 'app/src/bejeweled3_intro_movie.cpp', (here / 'intro_movie.cpp').read_text())
a = '    src/bejeweled3_frame_hooks.cpp\n'
edit(root / 'app/CMakeLists.txt', [(a, a + f'    src/bejeweled3_intro_movie.cpp  # {MARK}\n')])
edit(root / 'sdk/cmake/rexglue_vita.cmake', [('        SceNpTrophy_stub z pthread', '        SceAvPlayer_stub SceNpTrophy_stub z pthread')],
     'SceAvPlayer_stub')
edit(root / 'app/thirdparty/plume/plume_gxm.cpp', [
    ('void DisplayCallback(const void *data) {\n    const auto *d = static_cast<const DisplayCallbackData *>(data);\n',
     f'''// {MARK}: the intro movie has the screen until the game's intro loop is over.
extern "C" void bj3_intro_start() __attribute__((weak));
extern "C" const void *bj3_intro_picture() __attribute__((weak));
extern "C" void bj3_intro_game_shown() __attribute__((weak));
bool g_introDone = false;  // the display callback's thread only

void DisplayCallback(const void *data) {{
    const auto *d = static_cast<const DisplayCallbackData *>(data);
    if (!g_introDone && bj3_intro_picture && bj3_intro_picture()) {{
        sceDisplayWaitVblankStart();
        return;
    }}
'''),
    ('    if (d->vsync) sceDisplayWaitSetFrameBuf();\n}\n',
     '''    if (d->vsync || !g_introDone) sceDisplayWaitSetFrameBuf();
    if (!g_introDone) {
        g_introDone = true;
        if (bj3_intro_game_shown) bj3_intro_game_shown();
    }
}
'''),
    ('    InitHeaps();\n    auto mapped =', '    InitHeaps();\n    if (bj3_intro_start) bj3_intro_start();\n    auto mapped ='),
])
edit(root / 'sdk/src/kernel/xboxkrnl/xboxkrnl_io.cpp', [
    ('inline void NoteRead(uint64_t us, uint32_t bytes, const std::string_view path,\n',
     '}  // namespace\nextern "C" std::atomic<uint64_t> bj3_bytes_read;  // the loading screen\nstd::atomic<uint64_t> bj3_bytes_read{0};\nnamespace {\n'
     'inline void NoteRead(uint64_t us, uint32_t bytes, const std::string_view path,\n'),
    ('  g_io.bytes_read.fetch_add(bytes, std::memory_order_relaxed);\n',
     '  g_io.bytes_read.fetch_add(bytes, std::memory_order_relaxed);\n  bj3_bytes_read.fetch_add(bytes, std::memory_order_relaxed);\n'),
], 'bj3_bytes_read')
# main calls the function past the hook (its inlined copy, or __imp__): the plain call in its place (after every codegen).
n = 0
for p in sorted((root / 'app/generated').rglob('*.cpp')):
    s = p.read_text()
    t = s.replace('\tREX_INL(sub_82316FF8)(ctx, base);', '\tsub_82316FF8(ctx, base);').replace('\t__imp__sub_82316FF8(ctx, base);', '\tsub_82316FF8(ctx, base);')
    n += t.count('\tsub_82316FF8(ctx, base);')
    put(p, t)
assert n == 1, f'the call that makes the movie player: found {n} times'
