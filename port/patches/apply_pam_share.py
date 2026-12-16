#!/usr/bin/env python3
"""PopAnim frame sharing (Vita memory: ~100 MB of the game heap): copies src_overlay/bejeweled3_pam_share.cpp into
the work tree, adds it to the app's sources and links with -Wl,--wrap for free (sub_825DD1B0), LoadSpriteDef
(__imp__sub_82433808) and the frame vector's resize (__imp__sub_82429B08). Idempotent.
    python3 apply_pam_share.py <port dir> [~/bj3vita]
"""
import pathlib, sys

port = pathlib.Path(sys.argv[1])
root = pathlib.Path(sys.argv[2] if len(sys.argv) > 2 else pathlib.Path.home() / 'bj3vita')

src = (port / 'src_overlay/bejeweled3_pam_share.cpp').read_text().replace('\r\n', '\n')
dst = root / 'app/src/bejeweled3_pam_share.cpp'
if not dst.exists() or dst.read_text() != src:
    dst.write_text(src)

cm = root / 'app/CMakeLists.txt'
s0 = s = cm.read_text()
if 'bejeweled3_pam_share.cpp' not in s:
    old = '    src/bejeweled3_debug_hooks.cpp\n'
    assert s.count(old) == 1, 'CMakeLists sources anchor'
    s = s.replace(old, old + '    src/bejeweled3_pam_share.cpp\n')
if 'wrap=__imp__sub_82433808' not in s:
    old = 'option(BEJEWELED3_RNG_TRACE '
    assert s.count(old) == 1, 'CMakeLists RNG_TRACE anchor'
    s = s.replace(old, '# PopAnim frame sharing (src/bejeweled3_pam_share.cpp, port/patches/apply_pam_share.py)\n'
                       'target_link_options(bejeweled3 PRIVATE "-Wl,--wrap=sub_825DD1B0" '
                       '"-Wl,--wrap=__imp__sub_82433808" "-Wl,--wrap=__imp__sub_82429B08")\n' + old)
if s != s0:
    cm.write_text(s)
print('pam share applied')
