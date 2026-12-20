#!/usr/bin/env python3
"""The native sound engine (sound_engine.cpp; 2026-12-19, NATIVE_REWRITE_PLAN.md) in place of FMOD: the engine as
src/bejeweled3_sound.cpp, libxmp's small player (port/thirdparty/libxmp, MIT) as a static library, and the hook in the C
wrappers the game calls FMOD through. Needs sounds.bin (port/tools/rsb_vita_sounds.py); without it nothing changes.
Off: nosnd.txt. Idempotent; re-run after every codegen (restore.sh)."""
import pathlib
import re
import shutil
import sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita') / 'app'
MARK = 'apply_vita_sound.py'
here = pathlib.Path(__file__).resolve().parent
FN = ('8254DEF0 8283A4D8 8283A650 8283A6B0 8283A710 8283A770 8283A7D0 8283A830 8283A890 8283A8F8 8283A910 8283A928 8283A940 '
      '8283A958 8283A970 8283A988 8283A9A0 8283A9B8 8283A9D8 8283A9F0 8283AA08 8283AA20 8283AA38 8283AA50 8283AA68 8283AA80 '
      '8283AA98 8283AB00 8283AB18 8283AB30 8283AB48').split()


def put(p, s):
    if not p.exists() or p.read_text() != s:
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(s)
        print('sound:', p.name)


put(root / 'src/bejeweled3_sound.cpp', (here / 'sound_engine.cpp').read_text())
src, dst = here.parent / 'thirdparty/libxmp', root / 'thirdparty/libxmp'
for f in src.rglob('*'):
    if f.is_file():
        t = dst / f.relative_to(src)
        if not t.exists() or t.read_bytes() != f.read_bytes():
            t.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, t)
c = root / 'CMakeLists.txt'
s = c.read_text()
if MARK not in s:
    a = '    src/bejeweled3_frame_hooks.cpp\n'
    assert s.count(a) == 1
    s = s.replace(a, a + f'    src/bejeweled3_sound.cpp  # {MARK}\n')
    s = s.rstrip('\n') + f'''

# libxmp's small player (MIT) for the music module ({MARK})
enable_language(C)
file(GLOB BJ3_XMP_SOURCES CONFIGURE_DEPENDS thirdparty/libxmp/src/lite/*.c)
add_library(bj3_xmp STATIC ${{BJ3_XMP_SOURCES}})
target_include_directories(bj3_xmp PUBLIC thirdparty/libxmp/include PRIVATE thirdparty/libxmp/src)
target_compile_definitions(bj3_xmp PUBLIC LIBXMP_STATIC PRIVATE LIBXMP_CORE_PLAYER _REENTRANT)
target_compile_options(bj3_xmp PRIVATE -O3 -w)
if(REXGLUE_PLATFORM_VITA)
    target_compile_options(bj3_xmp PRIVATE -mcpu=cortex-a9 -mfpu=neon)
endif()
target_link_libraries(bejeweled3 PRIVATE bj3_xmp)
'''
    put(c, s)
left = set(FN)
for p in sorted((root / 'generated/default').glob('bejeweled3_recomp.*.cpp')):
    s = p.read_text()
    o = s
    for m in list(re.finditer(r'DEFINE_REX_FUNC\(sub_([0-9A-F]{8})\) \{\n\tREX_FUNC_PROLOGUE\(\);\n', s))[::-1]:
        if m[1] in left:
            left.discard(m[1])
            if MARK not in s[m.end():m.end() + 120]:
                s = s[:m.end()] + f'\tif (Bj3SoundCall(0x{m[1]}u, ctx, base)) return;  // {MARK}\n' + s[m.end():]
    if s != o:
        if 'bool Bj3SoundCall(' not in s:
            i = s.index('\n', s.index('#include "')) + 1
            s = s[:i] + 'bool Bj3SoundCall(uint32_t fn, PPCContext& __restrict ctx, uint8_t* base);\n' + s[i:]
        put(p, s)
if left:
    sys.exit(f'sound: functions not found: {sorted(left)}')
