//
// plume GXM back end (bejeweled3 Vita port): plume's render interface on the PS Vita. MIT, as plume.
//
// Milestone 2 (2026-12-16): draws execute on GXM. The game's shaders come from the user's shader pack
// (ux0:data/bejeweled3/vita_shaders.pack, port/tools/vita_cg.py) as Cg; libshacccg (ur0:data/libshacccg.suprx, through
// vitaShaRK) compiles each once and the GXP is kept in ux0:data/bejeweled3/gxp/. Renut's own host shaders (present, the
// overlay) are Cg in plume_gxm.cpp. Recording is execution: a command list issues its GXM calls as Renut records them
// (one context, one thread at a time); a scene is open while a framebuffer is bound; CPU copies wait for the GPU work
// that reads or writes what they touch (fragment notifications count the scenes done).
//
// Memory: buffers in mapped LPDDR (uncached), textures and render targets in mapped CDRAM; both are heaps carved from a
// few large memblocks, with a memblock of its own for whatever does not fit. getDeviceAddress returns the CPU address.
//
#pragma once

#include "plume_render_interface.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace plume {
    struct GxmStats {
        std::atomic<uint64_t> draws{0}, clears{0}, copies{0}, presents{0}, buffers{0}, bufferBytes{0}, textures{0};
        std::atomic<uint64_t> textureBytes{0}, scenes{0}, waits{0}, waitUs{0}, compiles{0}, compileMs{0}, gxpCacheHits{0};
        std::atomic<uint64_t> skippedDraws{0}, cpuCopyBytes{0}, heapFallbacks{0};
    };
    GxmStats &GetGxmStats();

    // Where the back end's messages go (stderr until set).
    void SetGxmLogCallback(void (*callback)(const char *message));

    // The blend constant (GXM has none: blends that use it are drawn with ONE / ZERO in its place; logged once).
    bool GxmSetBlendConstant(RenderCommandList *commandList, const float rgba[4]);

    // False when the pipeline's shaders are unusable (not in the pack, or their Cg did not compile).
    bool GxmPipelineUsable(const RenderPipeline *pipeline);

    std::unique_ptr<RenderInterface> CreateGxmInterface();
}
