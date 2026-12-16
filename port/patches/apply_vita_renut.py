#!/usr/bin/env python3
"""Vita, step 5 (port/OPTIMIZATIONS.md, Vita build): Renut's renderer on plume's GXM back end (port/vita/plume).

Backend::Gxm beside D3D12, Vulkan and Deko3D. Milestone 1: the GXM back end makes every object it is asked for, so the
"was it created" checks answer yes; there is no device loss; memory use is the back end's own count; the blend constant
waits for milestone 2 (it has nothing to draw with yet). Idempotent: an edit already present is skipped.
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


G = 'app/src/renut_engine/gpu/'
edit(G + 'backend/backend.h', [
    ('enum class Backend { D3D12, Vulkan, Deko3D };',
     'enum class Backend { D3D12, Vulkan, Deko3D, Gxm };  // bejeweled3-vita: Gxm, plume_gxm on the PS Vita'),
    ('inline bool IsDeko3D() { return ActiveBackend() == Backend::Deko3D; }\n',
     'inline bool IsDeko3D() { return ActiveBackend() == Backend::Deko3D; }\n'
     '// bejeweled3-vita: plume\'s GXM back end (port/vita/plume).\n'
     'inline bool IsGxm() { return ActiveBackend() == Backend::Gxm; }\n'),
])
edit(G + 'backend/backend.cpp', [
    ('#include <plume_vulkan.h>\n',
     '#include <plume_vulkan.h>\n'
     '#if defined(PLUME_GXM)\n#include <plume_gxm.h>  // bejeweled3-vita: the GXM back end\n#endif\n'),
    ('#elif defined(PLUME_DEKO3D) && defined(BEJEWELED3_NO_VULKAN)\n',
     '#elif defined(PLUME_GXM)\n  return Backend::Gxm;  // bejeweled3-vita: the only back end with a GPU under it\n'
     '#elif defined(PLUME_DEKO3D) && defined(BEJEWELED3_NO_VULKAN)\n'),
    ('  return backend == Backend::Vulkan ? "Vulkan" : backend == Backend::Deko3D ? "deko3d" : "D3D12";',
     '  return backend == Backend::Vulkan ? "Vulkan" : backend == Backend::Deko3D ? "deko3d"\n'
     '         : backend == Backend::Gxm  ? "GXM" : "D3D12";'),
    ('std::unique_ptr<plume::RenderInterface> CreateRenderInterface() {\n',
     'std::unique_ptr<plume::RenderInterface> CreateRenderInterface() {\n'
     '#if defined(PLUME_GXM)\n  if (IsGxm())\n    return plume::CreateGxmInterface();\n#endif\n'),
    ('bool TextureCreated(const plume::RenderTexture *texture) {\n  if (!texture)\n    return false;\n',
     'bool TextureCreated(const plume::RenderTexture *texture) {\n  if (!texture)\n    return false;\n'
     '  if (IsGxm())\n    return true;\n'),
    ('  if (!device)\n    return false;\n#if defined(PLUME_DEKO3D)\n  if (IsDeko3D()) {\n    if (!plume::Deko3DDeviceLost',
     '  if (!device || IsGxm())\n    return false;\n#if defined(PLUME_DEKO3D)\n  if (IsDeko3D()) {\n    if (!plume::Deko3DDeviceLost'),
    ('GpuMemoryUsage QueryGpuMemory(plume::RenderDevice *device) {\n  GpuMemoryUsage usage;\n  if (!device)\n    return usage;\n',
     'GpuMemoryUsage QueryGpuMemory(plume::RenderDevice *device) {\n  GpuMemoryUsage usage;\n  if (!device)\n    return usage;\n'
     '#if defined(PLUME_GXM)\n  if (IsGxm()) {\n    usage.local_used = plume::GetGxmStats().bufferBytes.load();\n'
     '    usage.valid = true;\n    return usage;\n  }\n#endif\n'),
    ('bool SetBlendConstant(plume::RenderCommandList *cmd, const float rgba[4]) {\n',
     'bool SetBlendConstant(plume::RenderCommandList *cmd, const float rgba[4]) {\n'
     '  if (IsGxm())\n    return true;  // bejeweled3-vita: milestone 2 (GXM draws)\n'),
    ('bool GraphicsPipelineCreated(const plume::RenderPipeline *pipeline) {\n  if (!pipeline)\n    return false;\n',
     'bool GraphicsPipelineCreated(const plume::RenderPipeline *pipeline) {\n  if (!pipeline)\n    return false;\n'
     '  if (IsGxm())\n    return true;\n'),
    ('  if (!device || !data || size == 0) {\n    RGPU_ERROR("Host shader',
     '  if (IsGxm() && device)  // bejeweled3-vita: milestone 1 shaders are placeholders\n'
     '    return device->createShader(nullptr, 0, "main", plume::RenderShaderFormat::UNKNOWN);\n'
     '  if (!device || !data || size == 0) {\n    RGPU_ERROR("Host shader'),
])
edit(G + 'render/shader_library.cpp', [
    ('#if defined(PLUME_DEKO3D)\n  // banjo-nx (2026-10-17): the deko3d back end\'s GLSL for uam, from the package in the NRO.\n',
     '  // bejeweled3-vita: milestone 1 shaders are placeholders (milestone 2: Cg compiled once on the console, O4).\n'
     '  if (IsGxm())\n    return device->createShader(nullptr, 0, "main", plume::RenderShaderFormat::UNKNOWN);\n'
     '#if defined(PLUME_DEKO3D)\n  // banjo-nx (2026-10-17): the deko3d back end\'s GLSL for uam, from the package in the NRO.\n'),
])
# The no-Vulkan branch speaks of deko3d's GLSL package: the Switch's. On the Vita it is Renut on GXM, nothing to check.
edit(G + 'banjo_renut_select.cpp', [
    ('    if (const size_t missing = deko3d::MissingGameShaders()) {\n      REXLOG_ERROR("[deko3d] {} of the game\'s shaders are in no GLSL package: deko3d_glsl.bin is missing beside the "\n                   "NRO (the web installer makes it from your game files); the game\'s own pictures will not be drawn",\n                   missing);\n    }\n    return true;',
     '#if defined(PLUME_DEKO3D)\n'
     '    if (const size_t missing = deko3d::MissingGameShaders()) {\n      REXLOG_ERROR("[deko3d] {} of the game\'s shaders are in no GLSL package: deko3d_glsl.bin is missing beside the "\n                   "NRO (the web installer makes it from your game files); the game\'s own pictures will not be drawn",\n                   missing);\n    }\n'
     '#endif\n    return true;'),
])
print('done')
