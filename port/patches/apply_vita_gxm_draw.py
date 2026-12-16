#!/usr/bin/env python3
"""Vita, renderer milestone 2 (port/OPTIMIZATIONS.md): Renut's draws on GXM.

* plume_gxm (port/vita/plume) executes the draws; this copies it into plume's folder again (as apply_vita_app.py).
* The game's shaders: shader_cache_vita.cpp loads ux0:data/bejeweled3/vita_shaders.pack at start (the user's own data,
  port/tools/vita_cg.py), so the entry count is set at run time (not const on the Vita), and CreateCachedShader hands
  plume_gxm the pack's Cg record (VitaShaderRecord). Renut's host shaders go by name ("host" entry point).
* SetBlendConstant / GraphicsPipelineCreated ask plume_gxm (GxmSetBlendConstant, GxmPipelineUsable): a pipeline whose
  shaders are not in the pack is not usable, so Renut skips its draws as it does for a failed pipeline.
* libshacccg through vitaShaRK: vitashark, SceShaccCgExt (vitaShaRK refers to it), the SceShaccCg and taihen stubs.
Idempotent: an edit already present is skipped. Run after apply_vita_renut.py, apply_vita_shader_cache.py and
apply_vita_link.py.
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


for name in ('plume_gxm.h', 'plume_gxm.cpp'):
    shutil.copyfile(port / 'vita/plume' / name, root / 'app/thirdparty/plume' / name)
    print('copied', name)
shutil.copyfile(port / 'vita/renut/shader_cache_vita.cpp', root / 'app/src/renut_engine/gpu/shaders/shader_cache_vita.cpp')
print('copied shader_cache_vita.cpp')

G = 'app/src/renut_engine/gpu/'
edit(G + 'shaders/shader_cache.h', [
    ('extern const size_t g_shaderCacheEntryCount;\n',
     '#if defined(__vita__)\n'
     'extern size_t g_shaderCacheEntryCount;  // bejeweled3-vita: set when the shader pack loads (shader_cache_vita.cpp)\n'
     '// The pack\'s record for a shader (header + Cg) for plume_gxm, or null.\n'
     'const void *VitaShaderRecord(uint64_t hash, uint32_t *size);\n'
     '#else\n'
     'extern const size_t g_shaderCacheEntryCount;\n'
     '#endif\n'),
])
edit(G + 'render/shader_library.cpp', [
    ('  // bejeweled3-vita: milestone 1 shaders are placeholders (milestone 2: Cg compiled once on the console, O4).\n'
     '  if (IsGxm())\n    return device->createShader(nullptr, 0, "main", plume::RenderShaderFormat::UNKNOWN);\n',
     '#if defined(__vita__)\n'
     '  // bejeweled3-vita (milestone 2): the shader pack\'s Cg, compiled by plume_gxm (once: its GXP cache).\n'
     '  if (IsGxm()) {\n'
     '    uint32_t size = 0;\n'
     '    const void *record = VitaShaderRecord(entry.hash, &size);\n'
     '    return record ? device->createShader(record, size, "main", plume::RenderShaderFormat::UNKNOWN) : nullptr;\n'
     '  }\n'
     '#endif\n'),
])
edit(G + 'backend/backend.cpp', [
    ('  if (IsGxm() && device)  // bejeweled3-vita: milestone 1 shaders are placeholders\n'
     '    return device->createShader(nullptr, 0, "main", plume::RenderShaderFormat::UNKNOWN);\n',
     '  if (IsGxm() && device)  // bejeweled3-vita: plume_gxm has these as Cg, by name\n'
     '    return device->createShader(name, std::strlen(name), "host", plume::RenderShaderFormat::UNKNOWN);\n'),
    ('  if (IsGxm())\n    return true;  // bejeweled3-vita: milestone 2 (GXM draws)\n',
     '#if defined(PLUME_GXM)\n  if (IsGxm())\n    return plume::GxmSetBlendConstant(cmd, rgba);  // bejeweled3-vita\n#endif\n'),
    ('bool GraphicsPipelineCreated(const plume::RenderPipeline *pipeline) {\n  if (!pipeline)\n    return false;\n'
     '  if (IsGxm())\n    return true;\n',
     'bool GraphicsPipelineCreated(const plume::RenderPipeline *pipeline) {\n  if (!pipeline)\n    return false;\n'
     '#if defined(PLUME_GXM)\n  if (IsGxm())\n    return plume::GxmPipelineUsable(pipeline);  // bejeweled3-vita\n#endif\n'),
])
# Colour resolves drawn (resolve_copy_ps as Cg) instead of a CPU copy that waits for the GPU.
edit(G + 'render/draw.cpp', [
    ('} else if (IsDeko3D() && banjo::renut_gpu::DrawResolvesOn() && slice == 0 && z == 0 &&',
     '} else if ((IsDeko3D() || IsGxm()) && banjo::renut_gpu::DrawResolvesOn() && slice == 0 && z == 0 &&'),
    # plume_gxm: a pipeline whose Cg did not compile is created but not drawn; copy instead.
    ('    pipeline->setName("renut resolve copy");\n  }\n',
     '    pipeline->setName("renut resolve copy");\n  }\n'
     '  if (IsGxm() && !GraphicsPipelineCreated(pipeline.get()))  // bejeweled3-vita\n    return false;\n'),
])
# The Vita's 960x540: a 3/4 render scale (code 6, 6x, is never used there), the nearest of Renut's being 2/3 (853x480,
# stretched to the screen: blurry). plume_gxm's Cg reads no scale code (vita_cg.py), so only the C++ side has it.
edit(G + 'render/render_scale.h', [
    ('  static constexpr uint32_t kNumerators[kCount] = {1, 2, 3, 2, 3, 4, 6, 4};\n'
     '  static constexpr uint32_t kDenominators[kCount] = {1, 3, 2, 1, 1, 1, 1, 3};\n',
     '#if defined(__vita__)  // bejeweled3-vita: code 6 is 3/4 (960x540, the screen), not 6x\n'
     '  static constexpr uint32_t kNumerators[kCount] = {1, 2, 3, 2, 3, 4, 3, 4};\n'
     '  static constexpr uint32_t kDenominators[kCount] = {1, 3, 2, 1, 1, 1, 4, 3};\n'
     '#else\n'
     '  static constexpr uint32_t kNumerators[kCount] = {1, 2, 3, 2, 3, 4, 6, 4};\n'
     '  static constexpr uint32_t kDenominators[kCount] = {1, 3, 2, 1, 1, 1, 1, 3};\n'
     '#endif\n'),
])
p = root / (G + 'backend/backend.cpp')
s = p.read_text()
if '#include <cstring>' not in s:
    s = '#include <cstring>\n' + s
    p.write_text(s)
edit('app/thirdparty/plume/CMakeLists.txt', [
    ('    target_link_libraries(plume PUBLIC SceGxm_stub SceDisplay_stub SceKernelDmacMgr_stub)\n',
     '    target_link_libraries(plume PUBLIC SceGxm_stub SceDisplay_stub SceKernelDmacMgr_stub)\n'
     '    # bejeweled3-vita (milestone 2): libshacccg through vitaShaRK compiles the shader pack\'s Cg (apply_vita_gxm_draw.py)\n'
     '    target_link_libraries(plume PUBLIC vitashark SceShaccCgExt SceShaccCg_stub taihen_stub)\n'),
])
print('done')
