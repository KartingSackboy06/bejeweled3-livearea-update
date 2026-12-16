#!/usr/bin/env python3
"""Vita, step 2 (port/OPTIMIZATIONS.md, Vita build): the SDK's CMake knows REXGLUE_PLATFORM_VITA.

Set by port/vita/cmake/vita-arm.cmake (copied to tools/vita/cmake/). What the Vita shares with the Switch: one static
executable (no shared libraries, no dlopen: the runtime and the GPU plugin are linked whole), no host tools (codegen
runs on the PC), libopus linked in, glslang's Unix layer on newlib pthreads, the switch_compat headers (endian.h,
netinet/ip.h). What it takes from the desktop: SDL3 (VitaSDK's package) for window, input and audio. Its own:
the core platform files (*_vita.cpp, port/vita/core), a 32-bit build (the SDK refuses one elsewhere), no -mcmodel,
no PIC.
Idempotent.
    python3 apply_vita_cmake.py [~/bj3vita]
"""
import pathlib, shutil, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
port = pathlib.Path(__file__).resolve().parent.parent


def edit(rel, pairs):
    p = root / rel
    s = orig = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    if s != orig:  # unchanged files keep their time stamps (no rebuild)
        p.write_text(s)
        print('patched', rel)


# Files of the port's own (toolchain, CMake module, platform sources).
copies = {
    'vita/cmake/vita-arm.cmake': 'tools/vita/cmake/vita-arm.cmake',
    'vita/cmake/rexglue_vita.cmake': 'sdk/cmake/rexglue_vita.cmake',
    'vita/bejeweled3_vita_defaults.toml': 'app/bejeweled3_vita_defaults.toml',  # compiled-in settings
}
for d in ('core',):
    src = port / 'vita' / d
    if src.is_dir():
        for f in sorted(src.iterdir()):
            copies[f'vita/{d}/{f.name}'] = f'sdk/src/{d}/{f.name}'
ff = port / 'vita' / 'ffmpeg' / 'config_vita_arm.h'
if ff.exists():
    copies['vita/ffmpeg/config_vita_arm.h'] = 'sdk/thirdparty/FFmpeg/config_vita_arm.h'
for src, dst in copies.items():
    s, d = port / src, root / dst
    if not s.exists():
        continue
    d.parent.mkdir(parents=True, exist_ok=True)
    if not d.exists() or d.read_bytes() != s.read_bytes():
        shutil.copyfile(s, d)
        print('copied', dst)

edit('sdk/CMakeLists.txt', [
    ('option(REXGLUE_PLATFORM_SWITCH             "Build for Nintendo Switch (devkitA64 + libnx; set by the toolchain file)" OFF)\n',
     'option(REXGLUE_PLATFORM_SWITCH             "Build for Nintendo Switch (devkitA64 + libnx; set by the toolchain file)" OFF)\n'
     'option(REXGLUE_PLATFORM_VITA               "Build for PS Vita (VitaSDK; set by tools/vita/cmake/vita-arm.cmake)" OFF)\n'),
    ('if(REXGLUE_PLATFORM_SWITCH)\n    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rexglue_switch.cmake)\nendif()\n',
     'if(REXGLUE_PLATFORM_SWITCH)\n    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rexglue_switch.cmake)\nendif()\n'
     'if(REXGLUE_PLATFORM_VITA)\n    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/rexglue_vita.cmake)\nendif()\n'),
    ('if(REXGLUE_PLATFORM_SWITCH)\n    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")',
     'if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")'),
    ('if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)',
     '# The Vita is the one 32-bit target (REX_ARCH_ARM32: rex/platform.h, port/OPTIMIZATIONS.md "Vita build").\n'
     'if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT REXGLUE_PLATFORM_VITA)'),
    ('if(NOT WIN32)\n    # Use appropriate code model based on architecture\n',
     '# Not on the Vita: ARM32 GCC has no -mcmodel, and a Vita executable is not position independent.\n'
     'if(NOT WIN32 AND NOT REXGLUE_PLATFORM_VITA)\n    # Use appropriate code model based on architecture\n'),
    ('    include_directories(BEFORE SYSTEM ${CMAKE_CURRENT_SOURCE_DIR}/switch_compat)\nelseif(WIN32)',
     '    include_directories(BEFORE SYSTEM ${CMAKE_CURRENT_SOURCE_DIR}/switch_compat)\n'
     'elseif(REXGLUE_PLATFORM_VITA)\n'
     '    # PS Vita, newlib on 32-bit ARM. Code detects it through __vita__ (rex/platform.h: REX_PLATFORM_VITA and,\n'
     '    # as the Switch, REX_PLATFORM_LINUX). The Switch\'s compat headers are newlib\'s gaps on the Vita too.\n'
     '    set(REX_PLATFORM "vita-arm32")\n'
     '    include_directories(BEFORE SYSTEM ${CMAKE_CURRENT_SOURCE_DIR}/switch_compat)\n'
     'elseif(WIN32)'),
    ('if(NOT REXGLUE_PLATFORM_SWITCH)\n    # Host tools.',
     'if(NOT REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_PLATFORM_VITA)\n    # Host tools.'),
])

edit('sdk/thirdparty/CMakeLists.txt', [
    ('if(NOT REXGLUE_PLATFORM_SWITCH)\n    list(APPEND REQUIRED_SUBMODULES sdl3)',
     'if(NOT REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_PLATFORM_VITA)  # the Vita uses VitaSDK\'s SDL3\n'
     '    list(APPEND REQUIRED_SUBMODULES sdl3)'),
    ('if(REXGLUE_PLATFORM_SWITCH)\n    # Its default "open in shell"',
     'if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n    # Its default "open in shell"'),
    ('if(NOT REXGLUE_PLATFORM_SWITCH)  # libnx backends replace SDL3 on Switch\n',
     'if(REXGLUE_PLATFORM_VITA)\n'
     '    # VitaSDK\'s SDL3 (vdpm sdl3; its Vita video, audio and gamepad drivers), linked statically.\n'
     '    # GLOBAL: the SDK\'s libraries (other directories) link SDL3::SDL3.\n'
     '    find_package(SDL3 REQUIRED CONFIG GLOBAL)\n'
     'elseif(NOT REXGLUE_PLATFORM_SWITCH)  # libnx backends replace SDL3 on Switch\n'),
    ('    if(REXGLUE_PLATFORM_SWITCH)\n        # glslang picks its OS layer',
     '    if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n        # glslang picks its OS layer'),
    ('    if(REXGLUE_PLATFORM_SWITCH)\n        unset(UNIX)',
     '    if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n        unset(UNIX)'),
])

edit('sdk/thirdparty/FFmpeg/config.h', [
    ('#elif defined(__SWITCH__)\n/* Nintendo Switch',
     '#elif defined(__vita__)\n'
     '/* PS Vita (VitaSDK, ARMv7): the Switch\'s configuration as plain C, no assembly (port/vita/ffmpeg). */\n'
     '#include "config_vita_arm.h"\n'
     '#elif defined(__SWITCH__)\n/* Nintendo Switch'),
])

edit('sdk/src/core/CMakeLists.txt', [
    ('elseif(UNIX)\n    # Linux and macOS/Darwin share the POSIX sources;',
     'elseif(REXGLUE_PLATFORM_VITA)\n'
     '    # PS Vita (VitaSDK, newlib). As the Switch: the POSIX layer where newlib has it, files of its own where the\n'
     '    # Vita differs (port/vita/core; port/OPTIMIZATIONS.md, Vita build).\n'
     '    target_sources(rexcore PRIVATE\n'
     '        atomic_posix.cpp\n'
     '        clock_posix.cpp\n'
     '        dbg_posix.cpp\n'
     '        filesystem_posix.cpp\n'
     '        math_gcc.cpp\n'
     '        platform/console_posix.cpp\n'
     '        platform/env_posix.cpp\n'
     '        system_posix.cpp\n'
     '        threading_posix.cpp           # the Switch\'s newlib branches (no signals), threading_vita.h\n'
     '        threading_vita.cpp            # thread ids, priority and core helpers, robust-mutex stubs\n'
     '        dynlib_vita.cpp               # no dynamic loading\n'
     '        exception_handler_vita.cpp    # kubridge\'s exception handler (data aborts)\n'
     '        fiber_vita.cpp                # AAPCS32 context switch in assembly, without ucontext\n'
     '        mapped_memory_vita.cpp        # no file mmap: read into RAM\n'
     '        memory_vita.cpp               # rex::memory on kubridge reserve / commit / protect\n'
     '        seh_vita.cpp                  # SEH interface; faults inside SEH scopes are fatal\n'
     '        socket_vita.cpp               # no sockets (the game is offline)\n'
     '        vita_libc_supplement.c        # posix_memalign: newlib declares it, VitaSDK\'s libc.a lacks it\n'
     '    )\n'
     'elseif(UNIX)\n    # Linux and macOS/Darwin share the POSIX sources;'),
])

edit('sdk/src/ui/CMakeLists.txt', [
    ('if(REXGLUE_PLATFORM_SWITCH)\n    # ViNWindowSurface is header-only.',
     'if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n    # ViNWindowSurface is header-only. The Vita: no Vulkan surface.'),
])

edit('sdk/src/graphics/CMakeLists.txt', [
    ('if(REXGLUE_PLATFORM_SWITCH)\n    # Linked into the executable',
     'if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n    # Linked into the executable'),
])

edit('sdk/src/system/CMakeLists.txt', [
    ('if(REXGLUE_PLATFORM_SWITCH)\n    # A NRO is a single static executable',
     'if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n    # A NRO is a single static executable'),
])

edit('sdk/src/filesystem/CMakeLists.txt', [
    ('    target_link_libraries(rexopus INTERFACE "${_rex_opus_pl}/lib/libopus.a")\nendif()\n',
     '    target_link_libraries(rexopus INTERFACE "${_rex_opus_pl}/lib/libopus.a")\n'
     'elseif(REXGLUE_PLATFORM_VITA)\n'
     '    # VitaSDK\'s opus package.\n'
     '    if(NOT EXISTS "${VITASDK}/arm-vita-eabi/lib/libopus.a")\n'
     '        message(FATAL_ERROR "libopus not found in ${VITASDK}/arm-vita-eabi/lib (vdpm opus)")\n'
     '    endif()\n'
     '    target_include_directories(rexopus INTERFACE "${VITASDK}/arm-vita-eabi/include/opus")\n'
     '    target_link_libraries(rexopus INTERFACE "${VITASDK}/arm-vita-eabi/lib/libopus.a")\n'
     'endif()\n'),
])

edit('sdk/cmake/rexglue_helpers.cmake', [
    ('    if(REXGLUE_PLATFORM_SWITCH)\n        # Single static NRO: see cmake/rexglue_switch.cmake.',
     '    if(REXGLUE_PLATFORM_VITA)\n'
     '        # Single static eboot: see cmake/rexglue_vita.cmake.\n'
     '        rexglue_vita_configure_target(${target_name} ${ARGN})\n'
     '        return()\n'
     '    endif()\n'
     '    if(REXGLUE_PLATFORM_SWITCH)\n        # Single static NRO: see cmake/rexglue_switch.cmake.'),
])
print('done')
