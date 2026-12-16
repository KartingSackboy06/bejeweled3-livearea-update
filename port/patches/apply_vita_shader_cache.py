#!/usr/bin/env python3
"""Vita, step 6 (port/OPTIMIZATIONS.md, Vita build): no XenosRecomp in the Vita build; an empty shader cache.

XenosRecomp is a host tool, built as an ExternalProject with this build's compiler: arm-vita-eabi-g++ cannot build it
(and it would not run on the PC). The game's translated shaders must not go in the VPK either (O4). As on the Switch,
banjo_renut_shader_cache_override replaces the step: port/vita/renut/shader_cache_vita.cpp, a cache with no entry.
Idempotent: an edit already present is skipped.
"""
import pathlib, shutil, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
port = pathlib.Path(__file__).resolve().parent.parent


def edit(rel, pairs):
    p = root / rel
    s = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    p.write_text(s)
    print('patched', rel)


dst = root / 'app/src/renut_engine/gpu/shaders/shader_cache_vita.cpp'
shutil.copyfile(port / 'vita/renut/shader_cache_vita.cpp', dst)
print('copied', dst.relative_to(root))

edit('app/cmake/bejeweled3_renut_gpu.cmake', [
    ('if(REXGLUE_PLATFORM_VITA)\n    set(PLUME_PLATFORM_VITA ON CACHE BOOL "" FORCE)\nendif()\n',
     'if(REXGLUE_PLATFORM_VITA)\n    set(PLUME_PLATFORM_VITA ON CACHE BOOL "" FORCE)\n'
     '    # bejeweled3-vita: XenosRecomp is a host tool (not buildable with the Vita compiler) and the game\'s shaders\n'
     '    # never go in the VPK (O4): an empty cache (port/vita/renut/shader_cache_vita.cpp, apply_vita_shader_cache.py).\n'
     '    function(banjo_renut_shader_cache_override TARGET)\n'
     '        set(_bejeweled3_cache "${CMAKE_SOURCE_DIR}/src/renut_engine/gpu/shaders/shader_cache_vita.cpp")\n'
     '        target_sources(${TARGET} PRIVATE "${_bejeweled3_cache}")\n'
     '        set_source_files_properties("${_bejeweled3_cache}" PROPERTIES SKIP_PRECOMPILE_HEADERS ON)\n'
     '    endfunction()\n'
     'endif()\n'),
])
print('done')
