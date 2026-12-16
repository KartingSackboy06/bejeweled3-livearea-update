#!/usr/bin/env python3
"""Vita: the game's achievements become PS Vita trophies (port/vita/core/trophies_vita.cpp, NoTrpDrm plugin).

KernelState::LoadAchievementsData calls RexVitaTrophiesStart once the achievements are loaded (weak: a build
without trophies_vita.cpp runs as before). The trophy pack is built on the device from the game's own XDBF, never
shipped. apply_vita_cmake.py copies trophies_vita.cpp and rexglue_vita.cmake (which compiles it into the eboot and
links SceNpTrophy_stub and zlib). Idempotent; unchanged files are not rewritten.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
p = root / 'sdk/src/system/kernel_state.cpp'
s = orig = p.read_text()
old = ('    achievement_manager_.LoadUnlockState();\n'
       '  }\n'
       '}\n')
new = ('    achievement_manager_.LoadUnlockState();\n'
       '  }\n'
       '#if defined(__vita__)\n'
       '  // bejeweled3-vita (apply_vita_trophies.py): achievements as trophies.\n'
       '  if (RexVitaTrophiesStart) RexVitaTrophiesStart(this);\n'
       '#endif\n'
       '}\n')
decl_old = 'namespace rex::system {\n'
decl_new = ('#if defined(__vita__)\n'
            'namespace rex::system { class KernelState; }\n'
            'extern "C" void RexVitaTrophiesStart(rex::system::KernelState* ks) __attribute__((weak));\n'
            '#endif\n') + decl_old
for o, n in ((decl_old, decl_new), (old, new)):
    if n not in s:
        if s.count(o) != 1:
            sys.exit(f'kernel_state.cpp: anchor found {s.count(o)} times: {o[:60]!r}')
        s = s.replace(o, n)
if s != orig:
    p.write_text(s)
    print('patched', p)
