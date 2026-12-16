#!/usr/bin/env python3
"""Vita, step 8 (port/OPTIMIZATIONS.md, Vita build): the final link.

* plume (port/vita/plume) calls SceGxm, SceDisplay and the DMA manager: plume links their stubs itself, so CMake places
  them after libplume.a (listed only by the app, they came before it: sceDisplayWaitSetFrameBuf unresolved).
* glslang (the Vulkan path's GLSL compiler; linked, never run on the Vita) sets POSITION_INDEPENDENT_CODE on its targets:
  its GOT-relative relocations (R_ARM_BASE_PREL, type 25) are refused by vita-elf-create. Off on the Vita.
* pthread at the end of the line and creat / roundevenf in vita_libc_supplement.c: port/vita (copied by
  apply_vita_cmake.py, re-run it first).
Idempotent: an edit already present is skipped.
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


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


edit('app/thirdparty/plume/CMakeLists.txt', [
    ('if(PLUME_PLATFORM_VITA)\n    target_compile_definitions(plume PUBLIC PLUME_GXM=1)\nendif()\n',
     'if(PLUME_PLATFORM_VITA)\n    target_compile_definitions(plume PUBLIC PLUME_GXM=1)\n'
     '    # bejeweled3-vita: the stubs of what plume_gxm calls, after libplume.a on the link line (apply_vita_link.py)\n'
     '    target_link_libraries(plume PUBLIC SceGxm_stub SceDisplay_stub SceKernelDmacMgr_stub)\n'
     'endif()\n'),
])
edit('sdk/thirdparty/CMakeLists.txt', [
    ('    add_subdirectory(glslang)\n    if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n        unset(UNIX)\n    endif()\n',
     '    add_subdirectory(glslang)\n    if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n        unset(UNIX)\n    endif()\n'
     '    # bejeweled3-vita: vita-elf-create refuses PIC relocations (R_ARM_BASE_PREL); glslang forces PIC on (apply_vita_link.py)\n'
     '    if(REXGLUE_PLATFORM_VITA)\n'
     '        foreach(_vita_t GenericCodeGen MachineIndependent glslang SPIRV OGLCompiler OSDependent HLSL glslang-default-resource-limits)\n'
     '            if(TARGET ${_vita_t})\n'
     '                set_property(TARGET ${_vita_t} PROPERTY POSITION_INDEPENDENT_CODE OFF)\n'
     '            endif()\n'
     '        endforeach()\n'
     '    endif()\n'),
])
print('done')
