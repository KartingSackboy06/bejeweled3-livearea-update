#!/usr/bin/env python3
"""Vita, step 4 (port/OPTIMIZATIONS.md, Vita build): the app's CMake for REXGLUE_PLATFORM_VITA.

As on the Switch: one static link (Renut's renderer takes the SDK's ImGui, not a second copy), no X11, no PC-only
run-time checks (read-only constant and LR proofs, the diet census: they cost time on the console and the PC build
already checks them), bejeweled3_register.cpp at -O0 (one huge function run once; minutes of GCC time otherwise).
Idempotent.
    python3 apply_vita_app.py [~/bj3vita]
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


edit('app/src/renut_engine/gpu/gpu.cmake', [
    ('    if(NOT REXGLUE_PLATFORM_SWITCH)\n        target_sources(${TARGET} PRIVATE ${renut_imgui_sources})',
     '    if(NOT REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_PLATFORM_VITA)\n'
     '        target_sources(${TARGET} PRIVATE ${renut_imgui_sources})'),
    ('    elseif(NOT APPLE AND NOT REXGLUE_PLATFORM_SWITCH)\n',
     '    elseif(NOT APPLE AND NOT REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_PLATFORM_VITA)\n'),
])

edit('app/CMakeLists.txt', [
    ('if(NOT REXGLUE_PLATFORM_SWITCH)\n    list(APPEND _bejeweled3_round_definitions REX_R1_CHECK REX_LR_WRITE_SAME_CHECK)',
     'if(NOT REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_PLATFORM_VITA)\n'
     '    list(APPEND _bejeweled3_round_definitions REX_R1_CHECK REX_LR_WRITE_SAME_CHECK)'),
    ('if(NOT REXGLUE_PLATFORM_SWITCH)\n    foreach(target bejeweled3 bejeweled3_recomp)\n'
     '        if(TARGET ${target})\n            target_compile_definitions(${target} PRIVATE REX_DIET_CENSUS_ON)',
     'if(NOT REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_PLATFORM_VITA)\n    foreach(target bejeweled3 bejeweled3_recomp)\n'
     '        if(TARGET ${target})\n            target_compile_definitions(${target} PRIVATE REX_DIET_CENSUS_ON)'),
    ('if(REXGLUE_PLATFORM_SWITCH)\n    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/bejeweled3_register.cpp")',
     'if(REXGLUE_PLATFORM_SWITCH OR REXGLUE_PLATFORM_VITA)\n'
     '    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/bejeweled3_register.cpp")'),
    ('# Settings template next to the executable, only when there is none yet (the copy there is the user\'s to edit).\n'
     'if(NOT REXGLUE_PLATFORM_SWITCH)',
     '# Settings template next to the executable, only when there is none yet (the copy there is the user\'s to edit).\n'
     'if(NOT REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_PLATFORM_VITA)'),
])
# plume: the Vita's back end is GXM (port/vita/plume/plume_gxm.*, copied into plume's folder). plume's Vulkan back end
# is compiled too, as on the Switch without its driver: Renut's shared code names its types behind IsVulkan() checks.
# It never runs (volkInitialize fails: no Vulkan loader). RenderWindow is opaque: GXM shows frames through sceDisplay.
port = pathlib.Path(__file__).resolve().parent.parent
import shutil
for name in ('plume_gxm.h', 'plume_gxm.cpp'):
    s, d = port / 'vita' / 'plume' / name, root / 'app' / 'thirdparty' / 'plume' / name
    if s.exists() and (not d.exists() or d.read_bytes() != s.read_bytes()):
        shutil.copyfile(s, d)
        print('copied', d.relative_to(root))

edit('app/thirdparty/plume/plume_render_interface_types.h', [
    ('#elif defined(_WIN32)\n    // Native HWND handle to the target window.',
     '#elif defined(__vita__)\n'
     '    // PS Vita (plume_gxm): no window; GXM\'s display queue shows the frames. Opaque, unused.\n'
     '    typedef void* RenderWindow;\n'
     '#elif defined(_WIN32)\n    // Native HWND handle to the target window.'),
])
edit('app/thirdparty/plume/CMakeLists.txt', [
    ('option(PLUME_PLATFORM_SWITCH "Enable Nintendo Switch/libnx Vulkan integration" OFF)\n',
     'option(PLUME_PLATFORM_SWITCH "Enable Nintendo Switch/libnx Vulkan integration" OFF)\n'
     'option(PLUME_PLATFORM_VITA "PS Vita: the GXM back end only (no Vulkan)" OFF)\n'),
    ('# Platform-specific files\nif(APPLE)',
     '# Platform-specific files\n'
     'if(PLUME_PLATFORM_VITA)\n'
     '    list(APPEND PLUME_SOURCES plume_gxm.cpp plume_gxm.h)\n'
     'elseif(APPLE)'),
    ('# Create target\nadd_library(plume STATIC ${PLUME_SOURCES})\n',
     '# Create target\nadd_library(plume STATIC ${PLUME_SOURCES})\n'
     'if(PLUME_PLATFORM_VITA)\n'
     '    target_compile_definitions(plume PUBLIC PLUME_GXM=1)\n'
     'endif()\n'),
])
# volk: no dlopen on the Vita (no dlfcn.h); volkInitialize fails there as on the Switch.
edit('app/thirdparty/plume/contrib/volk/volk.c', [
    ('#elif !defined(__SWITCH__)\n#\tinclude <dlfcn.h>',
     '#elif !defined(__SWITCH__) && !defined(__vita__)\n#\tinclude <dlfcn.h>'),
    ('VkResult volkInitialize(void)\n{\n#if defined(__SWITCH__)\n',
     'VkResult volkInitialize(void)\n{\n#if defined(__SWITCH__) || defined(__vita__)\n'),
    ('#elif !defined(__SWITCH__)\n\t\tdlclose(loadedModule);',
     '#elif !defined(__SWITCH__) && !defined(__vita__)\n\t\tdlclose(loadedModule);'),
])
edit('app/cmake/bejeweled3_renut_gpu.cmake', [
    ('# The Switch build is a cross build on a Windows host:',
     '# PS Vita: plume\'s GXM back end only (port/vita/plume), no Vulkan driver: Renut\'s renderer always, on GXM.\n'
     'if(REXGLUE_PLATFORM_VITA)\n'
     '    set(PLUME_PLATFORM_VITA ON CACHE BOOL "" FORCE)\n'
     'endif()\n'
     '# The Switch build is a cross build on a Windows host:'),
    ('if(REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_SWITCH_LINK_NVK)\n    target_compile_definitions(banjo_renut_gpu PRIVATE BEJEWELED3_NO_VULKAN=1)',
     'if((REXGLUE_PLATFORM_SWITCH AND NOT REXGLUE_SWITCH_LINK_NVK) OR REXGLUE_PLATFORM_VITA)\n'
     '    target_compile_definitions(banjo_renut_gpu PRIVATE BEJEWELED3_NO_VULKAN=1)'),
])
# The VPK: eboot.bin (SELF), param.sfo with ATTRIBUTE2=12, LiveArea art (port/vita/sce_sys, made by
# tools/vita_livearea_art.py from the game's own art; shipped with the port). The link map as on the Switch, for console profiles.
edit('app/CMakeLists.txt', [
    ('# Lockstep gate (port/OPTIMIZATION_RULES.md 4.1)',
     'if(REXGLUE_PLATFORM_VITA)\n'
     '    # bejeweled3-vita: title id BJWL00003 (unique, 9 characters), the port\'s placeholder LiveArea art.\n'
     '    target_link_options(bejeweled3 PRIVATE "LINKER:-Map=${CMAKE_BINARY_DIR}/bejeweled3.map")\n'
     '    set(BEJEWELED3_VITA_SCE_SYS "${CMAKE_CURRENT_SOURCE_DIR}/../tools/vita/sce_sys" CACHE PATH\n'
     '        "LiveArea files of the VPK (port/vita/sce_sys)")\n'
     '    rexglue_vita_add_vpk(bejeweled3 TITLE_ID BJWL00003 NAME "Bejeweled 3" VERSION "01.00"\n'
     '        SCE_SYS "${BEJEWELED3_VITA_SCE_SYS}")\n'
     '    # Fixed settings compiled in (port/vita/bejeweled3_vita_defaults.toml) and the player\'s default file, as on\n'
     '    # the Switch (src/bejeweled3_app.h BuiltInConfig / DefaultConfigFile).\n'
     '    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/bejeweled3_vita_defaults.toml" BEJEWELED3_BUILTIN_CONFIG)\n'
     '    file(READ "${CMAKE_CURRENT_SOURCE_DIR}/bejeweled3_switch.toml" BEJEWELED3_PLAYER_CONFIG)\n'
     '    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS\n'
     '                 "${CMAKE_CURRENT_SOURCE_DIR}/bejeweled3_vita_defaults.toml"\n'
     '                 "${CMAKE_CURRENT_SOURCE_DIR}/bejeweled3_switch.toml")\n'
     '    configure_file("${CMAKE_CURRENT_SOURCE_DIR}/src/bejeweled3_builtin_config.h.in"\n'
     '                   "${CMAKE_CURRENT_BINARY_DIR}/builtin_config/bejeweled3_builtin_config.h" @ONLY)\n'
     '    target_include_directories(bejeweled3 PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/builtin_config")\n'
     '    target_compile_definitions(bejeweled3 PRIVATE BEJEWELED3_BUILTIN_CONFIG=1)\n'
     'endif()\n\n'
     '# Lockstep gate (port/OPTIMIZATION_RULES.md 4.1)'),
])
_s = port / 'vita' / 'bejeweled3_vita_defaults.toml'
_d = root / 'app' / 'bejeweled3_vita_defaults.toml'
if not _d.exists() or _d.read_bytes() != _s.read_bytes():
    shutil.copyfile(_s, _d)
# The LiveArea files beside the toolchain (tools/vita), where the CMake above looks for them.
for f in (port / 'vita' / 'sce_sys').rglob('*'):
    if f.is_file():
        d = root / 'tools' / 'vita' / 'sce_sys' / f.relative_to(port / 'vita' / 'sce_sys')
        d.parent.mkdir(parents=True, exist_ok=True)
        if not d.exists() or d.read_bytes() != f.read_bytes():
            shutil.copyfile(f, d)
print('done')
