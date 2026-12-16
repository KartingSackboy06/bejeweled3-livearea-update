//
// plume GXM back end, milestone 2 (see plume_gxm.h): Renut's draws on the PS Vita's GPU.
//
#include "plume_gxm.h"

#include <malloc.h>
#include <psp2/display.h>
#include <psp2/gxm.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <vitashark.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <unordered_map>

// vita_runtime.c: live host allocations of 64 KB+ summed by caller (heap growth diagnosis). Weak: optional.
extern "C" int RexVitaHeapReport(char *out, int cap, int top) __attribute__((weak));
extern "C" int RexVitaThreadReport(char *out, int cap) __attribute__((weak));

namespace plume {

namespace {

GxmStats g_stats;
void (*g_log)(const char *) = nullptr;

void Log(const char *fmt, ...) {
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    if (g_log) {
        g_log(buf);
    } else {
        fprintf(stderr, "[plume_gxm] %s\n", buf);
    }
}

// Logs a message the first few times a key comes up.
void LogLimited(const char *key, const char *fmt, ...) {
    static std::mutex m;
    static std::unordered_map<std::string, int> counts;
    {
        std::lock_guard lock(m);
        if (counts[key]++ >= 4) return;
    }
    char buf[768];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    Log("%s", buf);
}

constexpr uint32_t kDisplayWidth = 960, kDisplayHeight = 544, kDisplayStride = 960;
constexpr uint32_t kZeroStreamSlot = 16;  // Renut's kZeroStreamSlot (kMaxVertexStreams)

uint32_t AlignUp(uint32_t v, uint32_t a) { return (v + a - 1) & ~(a - 1); }

uint64_t Fnv64(const void *data, size_t size, uint64_t h = 0xcbf29ce484222325ull) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    for (size_t i = 0; i < size; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

// ---- GPU memory ----------------------------------------------------------------------------------------------------

// A mapped memblock carved first-fit (offsets and sizes in 256-byte units' bytes).
struct Heap {
    std::mutex mutex;
    uint8_t *base = nullptr;
    uint32_t size = 0;
    std::map<uint32_t, uint32_t> free;  // offset -> size
    SceUID uid = -1;

    bool init(SceKernelMemBlockType type, uint32_t bytes, const char *name) {
        uid = sceKernelAllocMemBlock(name, type, bytes, nullptr);
        if (uid < 0) return false;
        void *p = nullptr;
        sceKernelGetMemBlockBase(uid, &p);
        if (sceGxmMapMemory(p, bytes, SCE_GXM_MEMORY_ATTRIB_RW) < 0) {
            sceKernelFreeMemBlock(uid);
            uid = -1;
            return false;
        }
        base = static_cast<uint8_t *>(p);
        size = bytes;
        free[0] = bytes;
        return true;
    }
    uint8_t *alloc(uint32_t bytes, uint32_t align) {
        std::lock_guard lock(mutex);
        bytes = AlignUp(bytes ? bytes : 1, 256);
        for (auto it = free.begin(); it != free.end(); ++it) {
            const uint32_t start = AlignUp(it->first, align);
            const uint32_t end = it->first + it->second;
            if (start + bytes > end) continue;
            const uint32_t blockStart = it->first;
            free.erase(it);
            if (start > blockStart) free[blockStart] = start - blockStart;
            if (start + bytes < end) free[start + bytes] = end - (start + bytes);
            return base + start;
        }
        return nullptr;
    }
    bool owns(const uint8_t *p) const { return base && p >= base && p < base + size; }
    void release(uint8_t *p, uint32_t bytes) {
        std::lock_guard lock(mutex);
        bytes = AlignUp(bytes ? bytes : 1, 256);
        uint32_t off = uint32_t(p - base);
        auto next = free.lower_bound(off);
        if (next != free.end() && off + bytes == next->first) {
            bytes += next->second;
            next = free.erase(next);
        }
        if (next != free.begin()) {
            auto prev = std::prev(next);
            if (prev->first + prev->second == off) {
                prev->second += bytes;
                return;
            }
        }
        free[off] = bytes;
    }
};

Heap g_cdram;
// LPDDR: 8 MB heaps added as they fill (the guest's memory is committed from the same RAM as it is touched).
std::mutex g_lpddrMutex;
std::vector<std::unique_ptr<Heap>> g_lpddr;
constexpr uint32_t kLpddrChunk = 8u << 20;

struct GpuAlloc {
    uint8_t *ptr = nullptr;
    uint32_t size = 0;
    SceUID uid = -1;  // a memblock of its own (did not fit a heap)
    Heap *heap = nullptr;
};

void InitHeaps() {
    static bool done = false;
    if (done) return;
    done = true;
    // CDRAM: textures, render targets and the display's images. Some of it stays free for the system.
    for (uint32_t mb : {96u, 80u, 64u, 48u, 32u, 16u}) {
        if (g_cdram.init(SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, mb << 20, "plume_gxm_cdram")) {
            Log("CDRAM heap: %u MB", mb);
            break;
        }
    }
}

GpuAlloc GpuAllocate(uint32_t bytes, uint32_t align, bool preferCdram) {
    InitHeaps();
    GpuAlloc a;
    a.size = bytes;
    if (preferCdram && g_cdram.base) {
        if (uint8_t *p = g_cdram.alloc(bytes, align)) {
            a.ptr = p;
            a.heap = &g_cdram;
            return a;
        }
    }
    if (bytes <= kLpddrChunk / 2 && align <= 4096) {
        std::lock_guard lock(g_lpddrMutex);
        for (auto &h : g_lpddr) {
            if (uint8_t *p = h->alloc(bytes, align)) {
                a.ptr = p;
                a.heap = h.get();
                return a;
            }
        }
        auto h = std::make_unique<Heap>();
        if (h->init(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, kLpddrChunk, "plume_gxm_lpddr")) {
            a.ptr = h->alloc(bytes, align);
            a.heap = h.get();
            g_lpddr.push_back(std::move(h));
            if (a.ptr) return a;
        }
    }
    // Main memory is the game's: CDRAM before a memblock of its own.
    if (!preferCdram && g_cdram.base) {
        if (uint8_t *p = g_cdram.alloc(bytes, align)) {
            a.ptr = p;
            a.heap = &g_cdram;
            return a;
        }
    }
    // A memblock of its own (LPDDR, 4 KB pages).
    a.heap = nullptr;
    const uint32_t size = AlignUp(bytes ? bytes : 1, 4096);
    a.uid = sceKernelAllocMemBlock("plume_gxm_block", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, size, nullptr);
    if (a.uid < 0) {
        LogLimited("oom", "out of GPU memory: %u bytes (heaps full, memblock 0x%08X)", bytes, unsigned(a.uid));
        a.uid = -1;
        return a;
    }
    void *p = nullptr;
    sceKernelGetMemBlockBase(a.uid, &p);
    sceGxmMapMemory(p, size, SCE_GXM_MEMORY_ATTRIB_RW);
    a.ptr = static_cast<uint8_t *>(p);
    g_stats.heapFallbacks++;
    return a;
}

void GpuRelease(GpuAlloc &a) {
    if (!a.ptr) return;
    if (a.heap) {
        a.heap->release(a.ptr, a.size);
    } else if (a.uid >= 0) {
        sceGxmUnmapMemory(a.ptr);
        sceKernelFreeMemBlock(a.uid);
    }
    a = GpuAlloc{};
}

// ---- the GXM device state (one context) ----------------------------------------------------------------------------

struct DisplayCallbackData {
    void *address;
    bool vsync;
};

void DisplayCallback(const void *data) {
    const auto *d = static_cast<const DisplayCallbackData *>(data);
    SceDisplayFrameBuf fb{};
    fb.size = sizeof(fb);
    fb.base = d->address;
    fb.pitch = kDisplayStride;
    fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
    fb.width = kDisplayWidth;
    fb.height = kDisplayHeight;
    sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
    if (d->vsync) sceDisplayWaitSetFrameBuf();
}

struct GxmState {
    bool ready = false;
    SceGxmContext *ctx = nullptr;
    SceGxmShaderPatcher *patcher = nullptr;
    volatile unsigned int *notif = nullptr;
    uint32_t sceneSerial = 0;  // scenes ended (the GPU writes each one's serial when its fragments are done)
    bool inScene = false;
    // Deferred frees: memory the GPU may still read, released once the scene serial is done.
    std::vector<std::pair<uint32_t, GpuAlloc>> deferred;
    // Built-in data: index ramps, the host passes' corner stream, a zero stream, the transient ring.
    GpuAlloc ramp16, ramp32, corners, zeros;
    uint32_t ramp32Count = 0;
    GpuAlloc transient;
    uint32_t transientHead = 0, transientPart = 0;
    uint32_t transientPartSerial[3] = {};
} g;

constexpr uint32_t kTransientBytes = 3u << 20, kTransientPart = kTransientBytes / 3;
constexpr uint32_t kRamp16Count = 65536;

uint32_t CompletedSerial() { return g.notif ? *g.notif : 0; }

bool SerialDone(uint32_t serial) { return serial == 0 || int32_t(CompletedSerial() - serial) >= 0; }

void WaitSerial(uint32_t serial) {
    if (SerialDone(serial)) return;
    const uint64_t t0 = sceKernelGetProcessTimeWide();
    g_stats.waits++;
    while (!SerialDone(serial)) sceKernelDelayThread(50);
    g_stats.waitUs += sceKernelGetProcessTimeWide() - t0;
}

// The serial the open scene (or the next one) gets when it ends.
uint32_t PendingSerial() { return g.sceneSerial + 1; }

void ReleaseLater(GpuAlloc a, uint32_t serial) {
    if (!a.ptr) return;
    if (SerialDone(serial) && !(serial == PendingSerial() && g.inScene)) {
        GpuRelease(a);
        return;
    }
    g.deferred.emplace_back(serial, a);
}

void ProcessDeferred() {
    auto it = std::remove_if(g.deferred.begin(), g.deferred.end(), [](std::pair<uint32_t, GpuAlloc> &d) {
        if (!SerialDone(d.first)) return false;
        GpuRelease(d.second);
        return true;
    });
    g.deferred.erase(it, g.deferred.end());
}

// Per-frame scratch GPU memory (clear quads): three parts, one a frame, reused once the GPU finished that frame.
uint8_t *TransientAlloc(uint32_t bytes) {
    bytes = AlignUp(bytes, 16);
    if (g.transientHead + bytes > kTransientPart) return nullptr;
    uint8_t *p = g.transient.ptr + g.transientPart * kTransientPart + g.transientHead;
    g.transientHead += bytes;
    return p;
}

void TransientNextFrame() {
    g.transientPartSerial[g.transientPart] = PendingSerial() - (g.inScene ? 0 : 1);
    g.transientPart = (g.transientPart + 1) % 3;
    g.transientHead = 0;
    WaitSerial(g.transientPartSerial[g.transientPart]);
}

void *PatcherHostAlloc(void *, SceSize size) { return malloc(size); }
void PatcherHostFree(void *, void *mem) { free(mem); }

bool InitGxm() {
    if (g.ready) return true;
    SceGxmInitializeParams ip{};
    ip.flags = 0;
    ip.displayQueueMaxPendingCount = 2;
    ip.displayQueueCallback = DisplayCallback;
    ip.displayQueueCallbackDataSize = sizeof(DisplayCallbackData);
    ip.parameterBufferSize = 8u << 20;  // ~40 draws a frame: half the default (16 MB of main RAM)
    int r = sceGxmInitialize(&ip);
    if (r < 0) {
        Log("sceGxmInitialize failed: 0x%08X", unsigned(r));
        return false;
    }
    InitHeaps();
    auto mapped = [](SceKernelMemBlockType type, uint32_t size, SceGxmMemoryAttribFlags attr) -> void * {
        size = AlignUp(size, type == SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW ? 256 * 1024 : 4096);
        SceUID uid = sceKernelAllocMemBlock("plume_gxm_ctx", type, size, nullptr);
        if (uid < 0) return nullptr;
        void *p = nullptr;
        sceKernelGetMemBlockBase(uid, &p);
        sceGxmMapMemory(p, size, attr);
        return p;
    };
    auto usse = [](uint32_t size, bool vertex, unsigned int *offset) -> void * {
        size = AlignUp(size, 4096);
        SceUID uid = sceKernelAllocMemBlock("plume_gxm_usse", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, size, nullptr);
        if (uid < 0) return nullptr;
        void *p = nullptr;
        sceKernelGetMemBlockBase(uid, &p);
        if (vertex)
            sceGxmMapVertexUsseMemory(p, size, offset);
        else
            sceGxmMapFragmentUsseMemory(p, size, offset);
        return p;
    };
    SceGxmContextParams cp{};
    cp.hostMem = malloc(SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE);
    cp.hostMemSize = SCE_GXM_MINIMUM_CONTEXT_HOST_MEM_SIZE;
    cp.vdmRingBufferMem = mapped(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, SCE_GXM_DEFAULT_VDM_RING_BUFFER_SIZE,
                                 SCE_GXM_MEMORY_ATTRIB_READ);
    cp.vdmRingBufferMemSize = SCE_GXM_DEFAULT_VDM_RING_BUFFER_SIZE;
    cp.vertexRingBufferMem = mapped(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, SCE_GXM_DEFAULT_VERTEX_RING_BUFFER_SIZE,
                                    SCE_GXM_MEMORY_ATTRIB_READ);
    cp.vertexRingBufferMemSize = SCE_GXM_DEFAULT_VERTEX_RING_BUFFER_SIZE;
    cp.fragmentRingBufferMem = mapped(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE,
                                      SCE_GXM_DEFAULT_FRAGMENT_RING_BUFFER_SIZE, SCE_GXM_MEMORY_ATTRIB_READ);
    cp.fragmentRingBufferMemSize = SCE_GXM_DEFAULT_FRAGMENT_RING_BUFFER_SIZE;
    unsigned int fragUsseOffset = 0;
    cp.fragmentUsseRingBufferMem = usse(SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE, false, &fragUsseOffset);
    cp.fragmentUsseRingBufferMemSize = SCE_GXM_DEFAULT_FRAGMENT_USSE_RING_BUFFER_SIZE;
    cp.fragmentUsseRingBufferOffset = fragUsseOffset;
    r = sceGxmCreateContext(&cp, &g.ctx);
    if (r < 0) {
        Log("sceGxmCreateContext failed: 0x%08X", unsigned(r));
        return false;
    }
    constexpr uint32_t kPatcherBuffer = 256 * 1024, kPatcherUsse = 256 * 1024;
    SceGxmShaderPatcherParams pp{};
    pp.hostAllocCallback = PatcherHostAlloc;
    pp.hostFreeCallback = PatcherHostFree;
    pp.bufferMem = mapped(SCE_KERNEL_MEMBLOCK_TYPE_USER_RW_UNCACHE, kPatcherBuffer, SCE_GXM_MEMORY_ATTRIB_READ);
    pp.bufferMemSize = kPatcherBuffer;
    unsigned int vOff = 0, fOff = 0;
    pp.vertexUsseMem = usse(kPatcherUsse, true, &vOff);
    pp.vertexUsseMemSize = kPatcherUsse;
    pp.vertexUsseOffset = vOff;
    pp.fragmentUsseMem = usse(kPatcherUsse, false, &fOff);
    pp.fragmentUsseMemSize = kPatcherUsse;
    pp.fragmentUsseOffset = fOff;
    r = sceGxmShaderPatcherCreate(&pp, &g.patcher);
    if (r < 0) {
        Log("sceGxmShaderPatcherCreate failed: 0x%08X", unsigned(r));
        return false;
    }
    g.notif = sceGxmGetNotificationRegion();
    *g.notif = 0;
    // Index ramps for draws without an index buffer (GXM draws are always indexed).
    g.ramp16 = GpuAllocate(kRamp16Count * 2, 16, false);
    for (uint32_t i = 0; i < kRamp16Count; ++i) reinterpret_cast<uint16_t *>(g.ramp16.ptr)[i] = uint16_t(i);
    g.corners = GpuAllocate(64, 16, false);
    const float corners[] = {0.0f, 0.0f, 2.0f, 0.0f, 0.0f, 2.0f, 0.0f, 0.0f};
    std::memcpy(g.corners.ptr, corners, sizeof(corners));
    g.zeros = GpuAllocate(256, 16, false);
    std::memset(g.zeros.ptr, 0, 256);
    g.transient = GpuAllocate(kTransientBytes, 256, false);
    g.ready = g.ctx && g.patcher && g.ramp16.ptr && g.transient.ptr;
    Log("GXM ready: context, shader patcher, %s", g.ready ? "ok" : "FAILED");
    return g.ready;
}

const uint32_t *Ramp32(uint32_t count) {
    if (count > g.ramp32Count) {
        ReleaseLater(g.ramp32, PendingSerial());
        uint32_t n = std::max(count, 1u << 18);
        g.ramp32 = GpuAllocate(n * 4, 16, false);
        if (!g.ramp32.ptr) return nullptr;
        for (uint32_t i = 0; i < n; ++i) reinterpret_cast<uint32_t *>(g.ramp32.ptr)[i] = i;
        g.ramp32Count = n;
    }
    return reinterpret_cast<const uint32_t *>(g.ramp32.ptr);
}

// ---- shaders ------------------------------------------------------------------------------------------------------

struct __attribute__((packed)) PackShader {  // shader_cache_vita.cpp / vita_cg.py record header, then the Cg
    uint64_t hash;
    uint32_t stage, flags, textureMask, inputMask, bytes;
};

// Renut's host shaders (shaders/host/*.hlsl) as Cg. The fullscreen passes read corners (0,0) (2,0) (0,2) from aCorner
// in place of SV_VertexID; their push constants (UtilityPush) arrive as u_st (scale.xy, translate.xy) and u_params.
struct HostCg {
    const char *name;
    uint32_t stage;  // 0 vertex, 1 pixel
    const char *cg;
};
const HostCg kHostShaders[] = {
    {"present_vs", 0,
     "void main(float2 aCorner, uniform float4 u_st, out float4 oPos : POSITION, out float4 oUv : TEXCOORD0)\n"
     "{\n"
     "    oPos = float4(aCorner * float2(2.0, -2.0) + float2(-1.0, 1.0), 0.0, 1.0);\n"
     "    oUv = float4(aCorner * u_st.xy + u_st.zw, 0.0, 0.0);\n"
     "}\n"},
    {"present_ps", 1,
     "float4 main(float4 uv : TEXCOORD0, uniform sampler2D s0 : TEXUNIT0, uniform sampler2D s1 : TEXUNIT1,\n"
     "            uniform float4 u_params) : COLOR\n"
     "{\n"
     "    float4 color = tex2D(s0, uv.xy);\n"
     "    if (u_params.x < -0.5) {\n"
     "        float3 index = floor(saturate(color.rgb) * 255.0 + 0.5);\n"
     "        float2 r = tex2D(s1, float2((index.x + 0.5) / 256.0, 0.5 / 3.0)).rg;\n"
     "        float2 gg = tex2D(s1, float2((index.y + 0.5) / 256.0, 1.5 / 3.0)).rg;\n"
     "        float2 b = tex2D(s1, float2((index.z + 0.5) / 256.0, 2.5 / 3.0)).rg;\n"
     "        color.r = (floor(r.x * 255.0 + 0.5) * 4.0 + floor(r.y * 255.0 + 0.5)) / 1023.0;\n"
     "        color.g = (floor(gg.x * 255.0 + 0.5) * 4.0 + floor(gg.y * 255.0 + 0.5)) / 1023.0;\n"
     "        color.b = (floor(b.x * 255.0 + 0.5) * 4.0 + floor(b.y * 255.0 + 0.5)) / 1023.0;\n"
     "    } else {\n"
     "        color.rgb = pow(saturate(color.rgb), u_params.x);\n"
     "    }\n"
     "    return float4(color.rgb, 1.0);\n"
     "}\n"},
    {"overlay_vs", 0,
     "void main(float4 a0, float4 a8, float4 a12, uniform float4 u_st,\n"
     "          out float4 oPos : POSITION, out float4 oUv : TEXCOORD0, out float4 oColor : COLOR0)\n"
     "{\n"
     "    oPos = float4(a0.xy * u_st.xy + u_st.zw, 0.0, 1.0);\n"
     "    oUv = a8;\n"
     "    oColor = a12;\n"
     "}\n"},
    {"overlay_ps", 1,
     "float4 main(float4 uv : TEXCOORD0, float4 color : COLOR0, uniform sampler2D s0 : TEXUNIT0) : COLOR\n"
     "{\n"
     "    return color * tex2D(s0, uv.xy);\n"
     "}\n"},
    // Fullscreen passes that read texels: WPOS is the pixel centre; u_texel = (1/width, 1/height, push translate).
    {"resolve_copy_ps", 1,
     "float4 main(float4 wpos : WPOS, uniform sampler2D s0 : TEXUNIT0, uniform float4 u_texel) : COLOR\n"
     "{\n"
     "    return tex2D(s0, (wpos.xy + u_texel.zw) * u_texel.xy);\n"
     "}\n"},
    {"texture_mip_ps", 1,
     "float4 main(float4 wpos : WPOS, uniform sampler2D s0 : TEXUNIT0, uniform float4 u_texel,\n"
     "            uniform float4 u_params) : COLOR\n"
     "{\n"
     "    float box = u_params.x;\n"
     "    float2 origin = floor(wpos.xy) * box;\n"
     "    float4 sum = float4(0.0, 0.0, 0.0, 0.0);\n"
     "    for (int y = 0; y < 4; ++y)\n"
     "        for (int x = 0; x < 4; ++x)\n"
     "            if (float(x) < box && float(y) < box)\n"
     "                sum += tex2D(s0, min(origin + float2(x, y) + 0.5, 1.0 / u_texel.xy - 0.5) * u_texel.xy);\n"
     "    return sum / (box * box);\n"
     "}\n"},
    // The back end's own clears.
    {"gxm_clear_vs", 0,
     "void main(float2 aPos, uniform float4 u_z, out float4 oPos : POSITION)\n"
     "{\n"
     "    oPos = float4(aPos, u_z.x, 1.0);\n"
     "}\n"},
    {"gxm_clear_ps", 1,
     "float4 main(uniform float4 u_color) : COLOR\n"
     "{\n"
     "    return u_color;\n"
     "}\n"},
};

bool g_sharkReady = false;
// Renut creates shaders and pipelines from several threads; libshacccg and the shader patcher are not thread-safe.
std::recursive_mutex g_shaderMutex;

// Uniform writes sized to the parameter (a float4 write into a float is INVALID_VALUE).
void SetUniform(void *buf, const SceGxmProgramParameter *param, const float *v) {
    if (!buf || !param) return;
    unsigned n = sceGxmProgramParameterGetComponentCount(param) * std::max(1u, sceGxmProgramParameterGetArraySize(param));
    if (n > 4) n = 4;
    if (n) sceGxmSetUniformDataF(buf, param, 0, n, v);
}
void SharkLog(const char *msg, shark_log_level level, int line) {
    Log("  libshacccg %s, line %d: %s", level == SHARK_LOG_ERROR ? "error" : level == SHARK_LOG_WARNING ? "warning" : "info",
        line, msg);
}

// The GXP for a Cg text: from the cache in ux0:data/bejeweled3/gxp, else compiled (and kept there).
bool LoadOrCompile(const std::string &src, bool fragment, uint64_t key, std::vector<uint8_t> &gxp) {
    char path[128];
    const uint64_t textHash = Fnv64(src.data(), src.size());
    snprintf(path, sizeof(path), "ux0:data/bejeweled3/gxp/%016llx_%016llx.gxp", (unsigned long long)key,
             (unsigned long long)textHash);
    SceUID f = sceIoOpen(path, SCE_O_RDONLY, 0);
    if (f >= 0) {
        const int size = int(sceIoLseek(f, 0, SCE_SEEK_END));
        sceIoLseek(f, 0, SCE_SEEK_SET);
        gxp.resize(size_t(size > 0 ? size : 0));
        const int n = size > 0 ? sceIoRead(f, gxp.data(), gxp.size()) : 0;
        sceIoClose(f);
        if (n == size && size > 0 && sceGxmProgramCheck(reinterpret_cast<const SceGxmProgram *>(gxp.data())) == 0) {
            g_stats.gxpCacheHits++;
            return true;
        }
    }
    if (!g_sharkReady) {
        shark_install_log_cb(SharkLog);
        shark_set_warnings_level(SHARK_WARN_SILENT);
        const int r = shark_init_simple(nullptr);
        if (r < 0) {
            LogLimited("shark", "libshacccg could not be loaded from ur0:data/libshacccg.suprx (0x%08X): the game's "
                       "shaders cannot be compiled; install it (ShaRKBR33D) or copy a gxp cache", unsigned(r));
            return false;
        }
        g_sharkReady = true;
    }
    const uint64_t t0 = sceKernelGetProcessTimeWide();
    uint32_t size = uint32_t(src.size());
    SceGxmProgram *prog = shark_compile_shader_extended(src.c_str(), &size, fragment ? SHARK_FRAGMENT_SHADER
                                                                                     : SHARK_VERTEX_SHADER,
                                                        SHARK_OPT_DEFAULT, SHARK_ENABLE, SHARK_ENABLE, SHARK_DISABLE);
    g_stats.compiles++;
    g_stats.compileMs += (sceKernelGetProcessTimeWide() - t0) / 1000;
    if (!prog) {
        shark_clear_output();
        return false;
    }
    gxp.assign(reinterpret_cast<uint8_t *>(prog), reinterpret_cast<uint8_t *>(prog) + size);
    shark_clear_output();
    sceIoMkdir("ux0:data/bejeweled3/gxp", 0777);
    f = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (f >= 0) {
        sceIoWrite(f, gxp.data(), gxp.size());
        sceIoClose(f);
    }
    return true;
}

// A shader's Cg and compiled variants. Kept for the whole run (a few dozen): Renut frees RenderShaders once its
// pipelines exist (pipeline.cpp, the prebuild's shaders), and the pipelines here keep using the core.
struct ShaderCore {
    bool valid = false;
    bool host = false;
    std::string name;
    uint64_t hash = 0;
    uint32_t stage = 0, textureMask = 0, inputMask = 0;
    std::string cg;

    struct Variant {
        uint32_t key = 0;
        bool failed = false;
        std::vector<uint8_t> gxp;
        SceGxmShaderPatcherId id = nullptr;
        const SceGxmProgram *program = nullptr;
    };
    std::vector<std::unique_ptr<Variant>> variants;

    // key: the vertex inputs read as BGRA (bit = location).
    const Variant *get(uint32_t key) {
        std::lock_guard<std::recursive_mutex> lock(g_shaderMutex);
        for (auto &v : variants)
            if (v->key == key) return v->failed ? nullptr : v.get();
        auto v = std::make_unique<Variant>();
        v->key = key;
        const std::string &src = cg;  // BGRA inputs: the g_Bgra uniform (vita_cg.py), so one GXP a shader
        if (!InitGxm() || !LoadOrCompile(src, stage == 1, hash ^ (uint64_t(key) << 40), v->gxp) ||
            sceGxmShaderPatcherRegisterProgram(g.patcher, reinterpret_cast<const SceGxmProgram *>(v->gxp.data()),
                                               &v->id) < 0) {
            Log("shader %s %016llX (variant %X) is unusable: its Cg did not compile or register", name.c_str(),
                (unsigned long long)hash, key);
            v->failed = true;
        } else {
            v->program = sceGxmShaderPatcherGetProgramFromId(v->id);
        }
        variants.push_back(std::move(v));
        return variants.back()->failed ? nullptr : variants.back().get();
    }
};

std::map<std::pair<uint64_t, uint32_t>, std::unique_ptr<ShaderCore>> g_shaderCores;  // (hash, stage | host << 1)

// Renut's handle: the core it names.
struct GxmShader : RenderShader {
    ShaderCore *core = nullptr;
    void setName(const std::string &) override {}
};

// The core for (hash, stage, host); 'fill' sets up a new one.
template <typename Fill>
std::unique_ptr<GxmShader> ShaderHandle(uint64_t hash, uint32_t stage, bool host, Fill fill) {
    std::lock_guard<std::recursive_mutex> lock(g_shaderMutex);
    auto &slot = g_shaderCores[{hash, stage | (host ? 2u : 0u)}];
    if (!slot) {
        slot = std::make_unique<ShaderCore>();
        slot->hash = hash;
        slot->stage = stage;
        slot->host = host;
        fill(*slot);
    }
    auto h = std::make_unique<GxmShader>();
    h->core = slot.get();
    return h;
}

// ---- resources ---------------------------------------------------------------------------------------------------

struct GxmBuffer : RenderBuffer {
    RenderBufferDesc desc;
    GpuAlloc mem;
    uint32_t lastUse = 0;  // scene serial
    explicit GxmBuffer(const RenderBufferDesc &d) : desc(d) {
        // CDRAM (write-combined: the CPU writes these, the GPU reads them) except for buffers the CPU reads back.
        mem = GpuAllocate(uint32_t(d.size), 256, d.heapType != RenderHeapType::READBACK);
        if (mem.ptr && d.size <= (1u << 20)) std::memset(mem.ptr, 0, size_t(d.size));
        g_stats.buffers++;
        g_stats.bufferBytes += d.size;
    }
    ~GxmBuffer() override {
        g_stats.buffers--;
        g_stats.bufferBytes -= desc.size;
        ReleaseLater(mem, lastUse);
    }
    uint8_t *data() const { return mem.ptr; }
    void *map(uint32_t, const RenderRange *) override { return mem.ptr; }
    void unmap(uint32_t, const RenderRange *) override {}
    std::unique_ptr<RenderBufferFormattedView> createBufferFormattedView(RenderFormat) override {
        return std::make_unique<RenderBufferFormattedView>();
    }
    void setName(const std::string &) override {}
    uint64_t getDeviceAddress() const override { return uint64_t(uintptr_t(mem.ptr)); }
};

struct FormatInfo {
    SceGxmTextureFormat texture = SceGxmTextureFormat(0);
    SceGxmColorFormat color = SceGxmColorFormat(0);
    bool renderable = false;
    uint32_t blockBytes = 4;  // bytes per texel, or per 4x4 block when compressed
    bool compressed = false;
    bool supported = false;
};

FormatInfo GetFormatInfo(RenderFormat f) {
    FormatInfo i;
    i.supported = true;
    switch (f) {
    case RenderFormat::R8G8B8A8_TYPELESS:
    case RenderFormat::R8G8B8A8_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR;
        i.color = SCE_GXM_COLOR_FORMAT_U8U8U8U8_ABGR;
        i.renderable = true;
        break;
    case RenderFormat::B8G8R8A8_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB;
        i.color = SCE_GXM_COLOR_FORMAT_U8U8U8U8_ARGB;
        i.renderable = true;
        break;
    case RenderFormat::R8G8B8A8_SNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_S8S8S8S8_ABGR;
        break;
    case RenderFormat::R8_TYPELESS:
    case RenderFormat::R8_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_U8_1RRR;
        i.blockBytes = 1;
        break;
    case RenderFormat::R8G8_TYPELESS:
    case RenderFormat::R8G8_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_U8U8_GR;
        i.blockBytes = 2;
        break;
    case RenderFormat::R16G16_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_U16U16_GR;
        break;
    case RenderFormat::R16G16B16A16_FLOAT:
        i.texture = SCE_GXM_TEXTURE_FORMAT_F16F16F16F16_ABGR;
        i.color = SCE_GXM_COLOR_FORMAT_F16F16F16F16_ABGR;
        i.blockBytes = 8;
        break;
    case RenderFormat::R32_FLOAT:
        i.texture = SCE_GXM_TEXTURE_FORMAT_F32_R;
        break;
    case RenderFormat::BC1_TYPELESS:
    case RenderFormat::BC1_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_UBC1_ABGR;
        i.blockBytes = 8;
        i.compressed = true;
        break;
    case RenderFormat::BC2_TYPELESS:
    case RenderFormat::BC2_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_UBC2_ABGR;
        i.blockBytes = 16;
        i.compressed = true;
        break;
    case RenderFormat::BC3_TYPELESS:
    case RenderFormat::BC3_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_UBC3_ABGR;
        i.blockBytes = 16;
        i.compressed = true;
        break;
    case RenderFormat::BC4_TYPELESS:
    case RenderFormat::BC4_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_UBC4_1RRR;
        i.blockBytes = 8;
        i.compressed = true;
        break;
    case RenderFormat::BC5_TYPELESS:
    case RenderFormat::BC5_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_UBC5_00GR;
        i.blockBytes = 16;
        i.compressed = true;
        break;
    case RenderFormat::D24_UNORM_S8_UINT:
    case RenderFormat::D32_FLOAT:
    case RenderFormat::D32_FLOAT_S8_UINT:
    case RenderFormat::D16_UNORM:
        i.texture = SCE_GXM_TEXTURE_FORMAT_F32_R;  // not sampled by these games' passes
        break;
    default:
        i.supported = false;
        i.texture = SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR;
        break;
    }
    return i;
}

bool IsDepthFormat(RenderFormat f) {
    return f == RenderFormat::D24_UNORM_S8_UINT || f == RenderFormat::D32_FLOAT || f == RenderFormat::D32_FLOAT_S8_UINT ||
           f == RenderFormat::D16_UNORM;
}

struct GxmTexture : RenderTexture {
    RenderTextureDesc desc;
    FormatInfo info;
    GpuAlloc mem;
    uint8_t *pixels = nullptr;
    uint32_t stride = 0;  // bytes per texel row (per block row when compressed)
    uint32_t height = 0;  // rows of texels (of blocks)
    bool renderTarget = false, depth = false, swapchain = false, strided = false;
    SceGxmTexture gxm{};
    bool gxmOk = false;  // sceGxmTextureInit* accepted it
    SceGxmColorSurface surface{};
    bool surfaceReady = false;
    SceGxmDepthStencilSurface depthSurface{};
    SceGxmSyncObject *sync = nullptr;  // swap-chain images
    uint32_t lastUse = 0;
    bool gpuWritten = false;

    GxmTexture() { g_stats.textures++; }
    explicit GxmTexture(const RenderTextureDesc &d) : desc(d) {
        g_stats.textures++;
        info = GetFormatInfo(d.format);
        if (!info.supported) LogLimited("texfmt", "texture format %d is not handled: drawn as RGBA8", int(d.format));
        renderTarget = (d.flags & RenderTextureFlag::RENDER_TARGET) != 0;
        depth = (d.flags & RenderTextureFlag::DEPTH_TARGET) != 0 || IsDepthFormat(d.format);
        if (d.dimension != RenderTextureDimension::TEXTURE_2D)
            LogLimited("texdim", "texture dimension %d (%ux%ux%u): only 2D textures are drawn", int(d.dimension), d.width,
                       d.height, d.depth);
        const uint32_t w = std::max(d.width, 1u), h = std::max(d.height, 1u);
        if (depth) {
            // S8D24, tiled: 4 bytes a sample, 32x32 tiles.
            stride = AlignUp(w, 32) * 4;
            height = AlignUp(h, 32);
            mem = GpuAllocate(stride * height, 4096, true);
            pixels = mem.ptr;
            if (pixels) {
                sceGxmDepthStencilSurfaceInit(&depthSurface, SCE_GXM_DEPTH_STENCIL_FORMAT_S8D24,
                                              SCE_GXM_DEPTH_STENCIL_SURFACE_TILED, AlignUp(w, 32), pixels, nullptr);
                sceGxmDepthStencilSurfaceSetForceLoadMode(&depthSurface, SCE_GXM_DEPTH_STENCIL_FORCE_LOAD_ENABLED);
                sceGxmDepthStencilSurfaceSetForceStoreMode(&depthSurface, SCE_GXM_DEPTH_STENCIL_FORCE_STORE_ENABLED);
            }
        } else if (info.compressed) {
            stride = AlignUp((w + 3) / 4, 2) * info.blockBytes;  // 8 texels: 2 blocks
            height = (h + 3) / 4;
            mem = GpuAllocate(stride * height, 256, true);
            pixels = mem.ptr;
            if (pixels) gxmOk = sceGxmTextureInitLinear(&gxm, pixels, info.texture, w, h, 0) >= 0;
        } else {
            // Render targets: 32-texel rows (the colour surface), sampled as a strided texture; others: 8-texel rows.
            strided = renderTarget;
            stride = AlignUp(w, renderTarget ? 32 : 8) * info.blockBytes;
            height = h;
            mem = GpuAllocate(stride * height, renderTarget ? 4096 : 256, true);
            pixels = mem.ptr;
            if (pixels) {
                if (strided)
                    gxmOk = sceGxmTextureInitLinearStrided(&gxm, pixels, info.texture, w, h, stride) >= 0;
                else
                    gxmOk = sceGxmTextureInitLinear(&gxm, pixels, info.texture, w, h, 0) >= 0;
                if (!gxmOk) LogLimited("texinit", "sceGxmTextureInit failed: %ux%u format %08X stride %u", w, h, unsigned(info.texture), stride);
            }
        }
        // Every new texture starts zeroed: GPU memory is reused, and a texture sampled before its data arrives
        // (loading screens) otherwise shows the old contents (compressed: grey 4x4 blocks). Zero = black/clear.
        if (pixels) std::memset(pixels, 0, size_t(stride) * height);
        g_stats.textureBytes += mem.size;
    }
    ~GxmTexture() override {
        g_stats.textures--;
        g_stats.textureBytes -= mem.size;
        ReleaseLater(mem, lastUse);
    }
    const SceGxmColorSurface *colorSurface() {
        if (!surfaceReady && pixels) {
            SceGxmColorFormat cf = swapchain ? SCE_GXM_COLOR_FORMAT_U8U8U8U8_ABGR : info.color;
            sceGxmColorSurfaceInit(&surface, cf, SCE_GXM_COLOR_SURFACE_LINEAR, SCE_GXM_COLOR_SURFACE_SCALE_NONE,
                                   info.blockBytes == 8 ? SCE_GXM_OUTPUT_REGISTER_SIZE_64BIT
                                                        : SCE_GXM_OUTPUT_REGISTER_SIZE_32BIT,
                                   desc.width, desc.height, stride / info.blockBytes, pixels);
            surfaceReady = true;
        }
        return surfaceReady ? &surface : nullptr;
    }
    std::unique_ptr<RenderTextureView> createTextureView(const RenderTextureViewDesc &d) const override;
    void setName(const std::string &) override {}
};

struct GxmTextureView : RenderTextureView {
    const GxmTexture *texture = nullptr;
    RenderTextureViewDesc desc;
};

std::unique_ptr<RenderTextureView> GxmTexture::createTextureView(const RenderTextureViewDesc &d) const {
    auto v = std::make_unique<GxmTextureView>();
    v->texture = this;
    v->desc = d;
    return v;
}

struct GxmAccelerationStructure : RenderAccelerationStructure {};
struct GxmSampler : RenderSampler {
    RenderSamplerDesc desc;
};
struct GxmPipelineLayout : RenderPipelineLayout {};
struct GxmCommandFence : RenderCommandFence {
    uint32_t serial = 0;
};
struct GxmCommandSemaphore : RenderCommandSemaphore {};

struct GxmDescriptorSet : RenderDescriptorSet {
    struct Tex {
        GxmTexture *texture = nullptr;
        RenderFormat viewFormat = RenderFormat::UNKNOWN;
        RenderComponentMapping mapping;
    };
    std::vector<Tex> textures;
    std::vector<const GxmSampler *> samplers;
    const GxmBuffer *buffer = nullptr;  // binding 0's buffer (the constant sets)
    uint64_t bufferOffset = 0;
    bool samplerSet = false, textureSet = false;

    explicit GxmDescriptorSet(const RenderDescriptorSetDesc &d) {
        for (uint32_t i = 0; i < d.descriptorRangesCount; ++i) {
            const RenderDescriptorRange &r = d.descriptorRanges[i];
            if (r.type == RenderDescriptorRangeType::SAMPLER) samplerSet = true;
            if (r.type == RenderDescriptorRangeType::TEXTURE) textureSet = true;
        }
    }
    void setBuffer(uint32_t binding, const RenderBuffer *b, uint64_t size, const RenderBufferStructuredView *,
                   const RenderBufferFormattedView *) override {
        (void)size;
        if (binding == 0) {
            buffer = static_cast<const GxmBuffer *>(b);
            bufferOffset = 0;
        }
    }
    void setTexture(uint32_t index, const RenderTexture *t, RenderTextureLayout, const RenderTextureView *v) override {
        if (index >= textures.size()) textures.resize(std::max<size_t>(index + 1, textures.size() * 2 + 16));
        Tex &e = textures[index];
        e.texture = const_cast<GxmTexture *>(static_cast<const GxmTexture *>(t));
        if (v) {
            const auto *view = static_cast<const GxmTextureView *>(v);
            e.viewFormat = view->desc.format;
            e.mapping = view->desc.componentMapping;
        } else {
            e.viewFormat = RenderFormat::UNKNOWN;
            e.mapping = RenderComponentMapping();
        }
    }
    void setSampler(uint32_t index, const RenderSampler *s) override {
        if (index >= samplers.size()) samplers.resize(std::max<size_t>(index + 1, samplers.size() * 2 + 8), nullptr);
        samplers[index] = static_cast<const GxmSampler *>(s);
    }
    void setAccelerationStructure(uint32_t, const RenderAccelerationStructure *) override {}
};

struct GxmFramebuffer : RenderFramebuffer {
    GxmTexture *color = nullptr;
    GxmTexture *depth = nullptr;
    uint32_t width = 0, height = 0;
    uint32_t getWidth() const override { return width; }
    uint32_t getHeight() const override { return height; }
};

struct GxmQueryPool : RenderQueryPool {
    std::vector<uint64_t> results;
    explicit GxmQueryPool(uint32_t count) : results(count, 0) {}
    void queryResults() override {}
    const uint64_t *getResults() const override { return results.data(); }
    uint32_t getCount() const override { return uint32_t(results.size()); }
};

// ---- render targets (GXM objects, by size) ------------------------------------------------------------------------

struct RenderTargetPool {
    std::vector<SceGxmRenderTarget *> targets;
    uint32_t used = 0;  // scenes this frame
};
std::map<uint64_t, RenderTargetPool> g_renderTargets;
constexpr uint32_t kScenesPerTarget = 8;

SceGxmRenderTarget *RenderTargetFor(uint32_t w, uint32_t h) {
    RenderTargetPool &pool = g_renderTargets[(uint64_t(w) << 32) | h];
    const uint32_t index = pool.used++ / kScenesPerTarget;
    while (pool.targets.size() <= index) {
        SceGxmRenderTargetParams p{};
        p.flags = 0;
        p.width = uint16_t(w);
        p.height = uint16_t(h);
        p.scenesPerFrame = kScenesPerTarget;
        p.multisampleMode = SCE_GXM_MULTISAMPLE_NONE;
        p.multisampleLocations = 0;
        p.driverMemBlock = -1;
        SceGxmRenderTarget *rt = nullptr;
        const int r = sceGxmCreateRenderTarget(&p, &rt);
        if (r < 0) {
            Log("sceGxmCreateRenderTarget(%ux%u) failed: 0x%08X", w, h, unsigned(r));
            return pool.targets.empty() ? nullptr : pool.targets.back();
        }
        pool.targets.push_back(rt);
    }
    return pool.targets[index];
}

void NewFrameRenderTargets() {
    for (auto &kv : g_renderTargets) kv.second.used = 0;
}

// ---- pipelines ---------------------------------------------------------------------------------------------------

SceGxmBlendFactor BlendFactor(RenderBlend b) {
    switch (b) {
    case RenderBlend::ZERO: return SCE_GXM_BLEND_FACTOR_ZERO;
    case RenderBlend::ONE: return SCE_GXM_BLEND_FACTOR_ONE;
    case RenderBlend::SRC_COLOR: return SCE_GXM_BLEND_FACTOR_SRC_COLOR;
    case RenderBlend::INV_SRC_COLOR: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_COLOR;
    case RenderBlend::SRC_ALPHA: return SCE_GXM_BLEND_FACTOR_SRC_ALPHA;
    case RenderBlend::INV_SRC_ALPHA: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    case RenderBlend::DEST_ALPHA: return SCE_GXM_BLEND_FACTOR_DST_ALPHA;
    case RenderBlend::INV_DEST_ALPHA: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_ALPHA;
    case RenderBlend::DEST_COLOR: return SCE_GXM_BLEND_FACTOR_DST_COLOR;
    case RenderBlend::INV_DEST_COLOR: return SCE_GXM_BLEND_FACTOR_ONE_MINUS_DST_COLOR;
    case RenderBlend::SRC_ALPHA_SAT: return SCE_GXM_BLEND_FACTOR_SRC_ALPHA_SATURATE;
    case RenderBlend::BLEND_FACTOR:
        LogLimited("blendk", "a blend uses the blend constant: GXM has none (ONE in its place)");
        return SCE_GXM_BLEND_FACTOR_ONE;
    case RenderBlend::INV_BLEND_FACTOR:
        LogLimited("blendk", "a blend uses the blend constant: GXM has none (ZERO in its place)");
        return SCE_GXM_BLEND_FACTOR_ZERO;
    default: return SCE_GXM_BLEND_FACTOR_ONE;
    }
}

SceGxmBlendFunc BlendFunc(RenderBlendOperation op) {
    switch (op) {
    case RenderBlendOperation::SUBTRACT: return SCE_GXM_BLEND_FUNC_SUBTRACT;
    case RenderBlendOperation::REV_SUBTRACT: return SCE_GXM_BLEND_FUNC_REVERSE_SUBTRACT;
    case RenderBlendOperation::MIN: return SCE_GXM_BLEND_FUNC_MIN;
    case RenderBlendOperation::MAX: return SCE_GXM_BLEND_FUNC_MAX;
    default: return SCE_GXM_BLEND_FUNC_ADD;
    }
}

uint8_t ColorMask(uint8_t plumeMask) {
    uint8_t m = 0;
    if (plumeMask & uint8_t(RenderColorWriteEnable::RED)) m |= SCE_GXM_COLOR_MASK_R;
    if (plumeMask & uint8_t(RenderColorWriteEnable::GREEN)) m |= SCE_GXM_COLOR_MASK_G;
    if (plumeMask & uint8_t(RenderColorWriteEnable::BLUE)) m |= SCE_GXM_COLOR_MASK_B;
    if (plumeMask & uint8_t(RenderColorWriteEnable::ALPHA)) m |= SCE_GXM_COLOR_MASK_A;
    return m;
}

SceGxmDepthFunc DepthFunc(RenderComparisonFunction f) {
    switch (f) {
    case RenderComparisonFunction::NEVER: return SCE_GXM_DEPTH_FUNC_NEVER;
    case RenderComparisonFunction::LESS: return SCE_GXM_DEPTH_FUNC_LESS;
    case RenderComparisonFunction::EQUAL: return SCE_GXM_DEPTH_FUNC_EQUAL;
    case RenderComparisonFunction::LESS_EQUAL: return SCE_GXM_DEPTH_FUNC_LESS_EQUAL;
    case RenderComparisonFunction::GREATER: return SCE_GXM_DEPTH_FUNC_GREATER;
    case RenderComparisonFunction::NOT_EQUAL: return SCE_GXM_DEPTH_FUNC_NOT_EQUAL;
    case RenderComparisonFunction::GREATER_EQUAL: return SCE_GXM_DEPTH_FUNC_GREATER_EQUAL;
    default: return SCE_GXM_DEPTH_FUNC_ALWAYS;
    }
}

SceGxmStencilFunc StencilFunc(RenderComparisonFunction f) {
    return SceGxmStencilFunc(DepthFunc(f));  // the same encoding (NEVER..ALWAYS)
}

SceGxmStencilOp StencilOp(RenderStencilOp op) {
    switch (op) {
    case RenderStencilOp::ZERO: return SCE_GXM_STENCIL_OP_ZERO;
    case RenderStencilOp::REPLACE: return SCE_GXM_STENCIL_OP_REPLACE;
    case RenderStencilOp::INCREMENT_AND_CLAMP: return SCE_GXM_STENCIL_OP_INCR;
    case RenderStencilOp::DECREMENT_AND_CLAMP: return SCE_GXM_STENCIL_OP_DECR;
    case RenderStencilOp::INVERT: return SCE_GXM_STENCIL_OP_INVERT;
    case RenderStencilOp::INCREMENT_AND_WRAP: return SCE_GXM_STENCIL_OP_INCR_WRAP;
    case RenderStencilOp::DECREMENT_AND_WRAP: return SCE_GXM_STENCIL_OP_DECR_WRAP;
    default: return SCE_GXM_STENCIL_OP_KEEP;
    }
}

bool AttributeFormat(RenderFormat f, SceGxmAttributeFormat &fmt, uint8_t &count, bool &bgra) {
    bgra = false;
    switch (f) {
    case RenderFormat::R32G32B32A32_FLOAT: fmt = SCE_GXM_ATTRIBUTE_FORMAT_F32; count = 4; return true;
    case RenderFormat::R32G32B32_FLOAT: fmt = SCE_GXM_ATTRIBUTE_FORMAT_F32; count = 3; return true;
    case RenderFormat::R32G32_FLOAT: fmt = SCE_GXM_ATTRIBUTE_FORMAT_F32; count = 2; return true;
    case RenderFormat::R32_FLOAT: fmt = SCE_GXM_ATTRIBUTE_FORMAT_F32; count = 1; return true;
    case RenderFormat::R16G16_FLOAT: fmt = SCE_GXM_ATTRIBUTE_FORMAT_F16; count = 2; return true;
    case RenderFormat::R16G16B16A16_FLOAT: fmt = SCE_GXM_ATTRIBUTE_FORMAT_F16; count = 4; return true;
    case RenderFormat::R16G16_SNORM: fmt = SCE_GXM_ATTRIBUTE_FORMAT_S16N; count = 2; return true;
    case RenderFormat::R16G16_UNORM: fmt = SCE_GXM_ATTRIBUTE_FORMAT_U16N; count = 2; return true;
    case RenderFormat::R16G16B16A16_SNORM: fmt = SCE_GXM_ATTRIBUTE_FORMAT_S16N; count = 4; return true;
    case RenderFormat::R16G16B16A16_UNORM: fmt = SCE_GXM_ATTRIBUTE_FORMAT_U16N; count = 4; return true;
    case RenderFormat::R8G8B8A8_UNORM: fmt = SCE_GXM_ATTRIBUTE_FORMAT_U8N; count = 4; return true;
    case RenderFormat::R8G8B8A8_SNORM: fmt = SCE_GXM_ATTRIBUTE_FORMAT_S8N; count = 4; return true;
    case RenderFormat::B8G8R8A8_UNORM: fmt = SCE_GXM_ATTRIBUTE_FORMAT_U8N; count = 4; bgra = true; return true;
    default: return false;
    }
}

struct GxmPipeline : RenderPipeline {
    ShaderCore *vs = nullptr, *ps = nullptr;
    bool usable = true;
    bool hostPass = false;  // a fullscreen pass (no vertex input: the corner stream)
    struct Element {
        uint32_t location, slot, offset;
        RenderFormat format;
    };
    std::vector<Element> elements;
    uint32_t slotStride[17] = {};
    bool slotInstanced[17] = {};
    uint32_t bgraMask = 0;
    RenderBlendDesc blend;
    RenderFormat colorFormat = RenderFormat::UNKNOWN, depthFormat = RenderFormat::UNKNOWN;
    bool depthEnabled = false, depthWrite = false, stencilEnabled = false;
    RenderComparisonFunction depthFunc = RenderComparisonFunction::ALWAYS;
    uint8_t stencilReadMask = 0xFF, stencilWriteMask = 0xFF;
    RenderStencilFaceDesc stencilFront;
    RenderCullMode cull = RenderCullMode::NONE;
    RenderFrontFace front = RenderFrontFace::CLOCKWISE;
    RenderPrimitiveTopology topology = RenderPrimitiveTopology::TRIANGLE_LIST;

    struct Vertex {
        uint64_t key;
        SceGxmVertexProgram *program = nullptr;
        const SceGxmProgram *gxp = nullptr;
        // stream index -> Renut slot
        std::vector<uint32_t> streamSlots;
    };
    std::deque<Vertex> vertexPrograms;  // deque: draw() keeps pointers across push_back
    struct Fragment {
        const SceGxmProgram *vertexGxp;
        uint32_t key;
        SceGxmFragmentProgram *program = nullptr;
    };
    std::deque<Fragment> fragmentPrograms;
    const ShaderCore::Variant *vsVariant = nullptr, *psVariant = nullptr;
    // Uniform parameters (found once).
    const SceGxmProgramParameter *uScreen0 = nullptr, *uScreen1 = nullptr, *uAlpha = nullptr, *uSt = nullptr,
                                 *uParams = nullptr, *uTexel = nullptr, *uBgra = nullptr;
    std::atomic<bool> resolved{false};

    void setName(const std::string &) override {}
    RenderPipelineProgram getProgram(const std::string &) const override { return {}; }

    bool resolve() {
        if (resolved.load(std::memory_order_acquire)) return usable;
        std::lock_guard<std::recursive_mutex> lock(g_shaderMutex);
        if (resolved.load(std::memory_order_relaxed)) return usable;
        usable = false;
        if (vs && ps && vs->valid && ps->valid) {
            vsVariant = vs->get(0);
            psVariant = ps->get(0);
            if (vsVariant && psVariant) {
                uScreen0 = sceGxmProgramFindParameterByName(vsVariant->program, "g_Screen0");
                uScreen1 = sceGxmProgramFindParameterByName(vsVariant->program, "g_Screen1");
                uBgra = sceGxmProgramFindParameterByName(vsVariant->program, "g_Bgra");
                uSt = sceGxmProgramFindParameterByName(vsVariant->program, "u_st");
                uAlpha = sceGxmProgramFindParameterByName(psVariant->program, "g_Alpha");
                uParams = sceGxmProgramFindParameterByName(psVariant->program, "u_params");
                uTexel = sceGxmProgramFindParameterByName(psVariant->program, "u_texel");
                usable = true;
            }
        }
        resolved.store(true, std::memory_order_release);
        return usable;
    }

    // The vertex program for the strides bound now.
    const Vertex *vertexProgram(const uint32_t *boundStride) {
        std::lock_guard<std::recursive_mutex> lock(g_shaderMutex);
        uint64_t key = 0xcbf29ce484222325ull;
        for (const Element &e : elements) key = Fnv64(&boundStride[e.slot], 4, key);
        for (const Vertex &v : vertexPrograms)
            if (v.key == key) return v.program ? &v : nullptr;
        Vertex v;
        v.key = key;
        v.gxp = vsVariant->program;
        std::vector<SceGxmVertexAttribute> attrs;
        std::vector<SceGxmVertexStream> streams;
        auto streamOf = [&](uint32_t slot) -> uint16_t {
            for (size_t i = 0; i < v.streamSlots.size(); ++i)
                if (v.streamSlots[i] == slot) return uint16_t(i);
            v.streamSlots.push_back(slot);
            SceGxmVertexStream s{};
            s.stride = uint16_t(slot == kZeroStreamSlot ? 0 : boundStride[slot]);
            s.indexSource = uint16_t(slotInstanced[slot] ? SCE_GXM_INDEX_SOURCE_INSTANCE_32BIT
                                                         : SCE_GXM_INDEX_SOURCE_INDEX_32BIT);
            streams.push_back(s);
            return uint16_t(v.streamSlots.size() - 1);
        };
        if (hostPass) {
            const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(v.gxp, "aCorner");
            if (!p) p = sceGxmProgramFindParameterByName(v.gxp, "aPos");
            if (p) {
                SceGxmVertexAttribute a{};
                a.streamIndex = 0;
                a.offset = 0;
                a.format = SCE_GXM_ATTRIBUTE_FORMAT_F32;
                a.componentCount = 2;
                a.regIndex = uint16_t(sceGxmProgramParameterGetResourceIndex(p));
                attrs.push_back(a);
                v.streamSlots.push_back(UINT32_MAX);  // the built-in stream
                SceGxmVertexStream s{};
                s.stride = 8;
                s.indexSource = SCE_GXM_INDEX_SOURCE_INDEX_16BIT;
                streams.push_back(s);
            }
        } else {
            for (const Element &e : elements) {
                char name[16];
                snprintf(name, sizeof(name), "a%u", e.location);
                const SceGxmProgramParameter *p = sceGxmProgramFindParameterByName(v.gxp, name);
                if (!p) continue;  // an input this shader does not read
                SceGxmAttributeFormat fmt;
                uint8_t count;
                bool bgra;
                if (!AttributeFormat(e.format, fmt, count, bgra)) {
                    LogLimited("attrfmt", "vertex input format %d is not handled", int(e.format));
                    continue;
                }
                SceGxmVertexAttribute a{};
                a.streamIndex = streamOf(e.slot);
                a.offset = uint16_t(e.slot == kZeroStreamSlot ? 0 : e.offset);
                a.format = uint8_t(fmt);
                a.componentCount = count;
                a.regIndex = uint16_t(sceGxmProgramParameterGetResourceIndex(p));
                attrs.push_back(a);
            }
        }
        const int r = sceGxmShaderPatcherCreateVertexProgram(g.patcher, vsVariant->id, attrs.data(), uint32_t(attrs.size()),
                                                             streams.data(), uint32_t(streams.size()), &v.program);
        if (r < 0) {
            Log("vertex program for %016llX: sceGxmShaderPatcherCreateVertexProgram failed 0x%08X (%u inputs)",
                (unsigned long long)vs->hash, unsigned(r), unsigned(attrs.size()));
            v.program = nullptr;
        }
        vertexPrograms.push_back(v);
        return vertexPrograms.back().program ? &vertexPrograms.back() : nullptr;
    }

    SceGxmFragmentProgram *fragmentProgram(const SceGxmProgram *vertexGxp, bool colorTarget, bool depthOnlyMask) {
        std::lock_guard<std::recursive_mutex> lock(g_shaderMutex);
        SceGxmBlendInfo bi{};
        uint8_t mask = colorTarget && !depthOnlyMask ? ColorMask(blend.renderTargetWriteMask) : 0;
        bi.colorMask = mask;
        if (blend.blendEnabled && colorTarget) {
            bi.colorFunc = BlendFunc(blend.blendOp);
            bi.alphaFunc = BlendFunc(blend.blendOpAlpha);
            bi.colorSrc = BlendFactor(blend.srcBlend);
            bi.colorDst = BlendFactor(blend.dstBlend);
            bi.alphaSrc = BlendFactor(blend.srcBlendAlpha);
            bi.alphaDst = BlendFactor(blend.dstBlendAlpha);
        } else {
            bi.colorFunc = SCE_GXM_BLEND_FUNC_NONE;
            bi.alphaFunc = SCE_GXM_BLEND_FUNC_NONE;
            bi.colorSrc = SCE_GXM_BLEND_FACTOR_ONE;
            bi.colorDst = SCE_GXM_BLEND_FACTOR_ZERO;
            bi.alphaSrc = SCE_GXM_BLEND_FACTOR_ONE;
            bi.alphaDst = SCE_GXM_BLEND_FACTOR_ZERO;
        }
        uint32_t key;
        std::memcpy(&key, &bi, 4);
        for (const Fragment &f : fragmentPrograms)
            if (f.vertexGxp == vertexGxp && f.key == key) return f.program;
        Fragment f{vertexGxp, key, nullptr};
        const bool plain = !blend.blendEnabled && mask == SCE_GXM_COLOR_MASK_ALL;
        const SceGxmOutputRegisterFormat out = GetFormatInfo(colorFormat).blockBytes == 8
                                                   ? SCE_GXM_OUTPUT_REGISTER_FORMAT_HALF4
                                                   : SCE_GXM_OUTPUT_REGISTER_FORMAT_UCHAR4;
        const int r = sceGxmShaderPatcherCreateFragmentProgram(g.patcher, psVariant->id, out, SCE_GXM_MULTISAMPLE_NONE,
                                                               plain ? nullptr : &bi, vertexGxp, &f.program);
        if (r < 0) {
            Log("fragment program for %016llX: sceGxmShaderPatcherCreateFragmentProgram failed 0x%08X",
                (unsigned long long)ps->hash, unsigned(r));
            f.program = nullptr;
        }
        fragmentPrograms.push_back(f);
        return f.program;
    }
};

// ---- command lists -----------------------------------------------------------------------------------------------

struct UtilityPushData {  // Renut's UtilityPush (backend/video.h)
    float scale[2];
    float translate[2];
    uint32_t textureIndex;
    uint32_t samplerIndex;
    float param0;
    float param1;
};

std::unique_ptr<GxmPipeline> g_clearPipeline;  // made with the device
// One-frame scene trace (presents 4800-4801, in play on the bot runs): what each GXM scene draws, to see where the
// scenes of a frame come from (each one loads and stores its surfaces on the tile GPU).
int g_traceFrames = 0;
uint64_t g_traceDraws = 0, g_traceClears = 0;
GxmFramebuffer *g_sceneFramebuffer = nullptr;   // the open scene's

void EndScene() {
    if (!g.inScene) return;
    SceGxmNotification n{g.notif, g.sceneSerial + 1};
    sceGxmEndScene(g.ctx, nullptr, &n);
    if (g_traceFrames > 0)
        Log("[trace]   end: %llu draws, %llu clears", (unsigned long long)(g_stats.draws.load() - g_traceDraws),
            (unsigned long long)(g_stats.clears.load() - g_traceClears));
    g.sceneSerial++;
    g.inScene = false;
    g_sceneFramebuffer = nullptr;
    g_stats.scenes++;
}

// Recorded, then run at executeCommandLists: Renut fills vertex streams and texture staging at the end of recording
// (FinishRecordingLocked: guest data read at submission, as the Xbox GPU reads it), so nothing may run before.
#define GXM_RECORD(...)                                                                                                \
    do {                                                                                                               \
        if (!replaying) {                                                                                              \
            ops.emplace_back(__VA_ARGS__);                                                                             \
            return;                                                                                                    \
        }                                                                                                              \
    } while (0)

struct GxmCommandList : RenderCommandList {
    std::vector<std::function<void()>> ops;
    bool replaying = false;
    void replay() {
        replaying = true;
        for (auto &op : ops) op();
        replaying = false;
        ops.clear();
    }
    GxmFramebuffer *framebuffer = nullptr;
    GxmPipeline *pipeline = nullptr;
    const GxmPipeline *appliedStatePipeline = nullptr;
    GxmDescriptorSet *textureSet = nullptr, *samplerSet = nullptr;
    GxmDescriptorSet *constantSets[3] = {};
    uint32_t constantOffsets[3] = {};
    uint8_t push[128] = {};
    struct Stream {
        const GxmBuffer *buffer = nullptr;
        uint64_t offset = 0;
        uint32_t stride = 0;
    } streams[17];
    uint32_t boundStride[17] = {};
    const GxmBuffer *indexBuffer = nullptr;
    uint64_t indexOffset = 0;
    RenderFormat indexFormat = RenderFormat::R16_UINT;
    RenderViewport viewport;
    RenderRect scissor;
    bool viewportSet = false, scissorSet = false, viewportDirty = true, scissorDirty = true;
    const SceGxmVertexProgram *boundVertex = nullptr;
    const SceGxmFragmentProgram *boundFragment = nullptr;
    uint32_t stencilRef = 0;

    void markDirty() {
        appliedStatePipeline = nullptr;
        boundVertex = nullptr;
        boundFragment = nullptr;
        viewportDirty = scissorDirty = true;
    }

    void endScene() { EndScene(); }

    bool beginScene() {
        if (g.inScene && g_sceneFramebuffer == framebuffer) return true;
        endScene();
        if (!framebuffer || !g.ready) return false;
        GxmTexture *c = framebuffer->color;
        const SceGxmColorSurface *cs = c ? c->colorSurface() : nullptr;
        if (!cs) {
            LogLimited("nocolor", "a framebuffer without a colour target (%ux%u): not drawn", framebuffer->width,
                       framebuffer->height);
            return false;
        }
        SceGxmRenderTarget *rt = RenderTargetFor(framebuffer->width, framebuffer->height);
        if (!rt) return false;
        const SceGxmDepthStencilSurface *ds =
            framebuffer->depth && framebuffer->depth->pixels ? &framebuffer->depth->depthSurface : nullptr;
        const int r = sceGxmBeginScene(g.ctx, 0, rt, nullptr, nullptr, c->swapchain ? c->sync : nullptr, cs, ds);
        if (r < 0) {
            LogLimited("beginscene", "sceGxmBeginScene failed: 0x%08X (%ux%u)", unsigned(r), framebuffer->width,
                       framebuffer->height);
            return false;
        }
        g.inScene = true;
        g_sceneFramebuffer = framebuffer;
        if (g_traceFrames > 0) {
            g_traceDraws = g_stats.draws.load();
            g_traceClears = g_stats.clears.load();
            Log("[trace] scene %ux%u fmt %08X%s%s (fb %p)", framebuffer->width, framebuffer->height,
                unsigned(c->info.texture), ds ? " +depth" : "", c->swapchain ? " swapchain" : "", (void *)framebuffer);
        }
        c->lastUse = PendingSerial();
        c->gpuWritten = true;
        if (framebuffer->depth) framebuffer->depth->lastUse = PendingSerial();
        markDirty();
        return true;
    }

    // Before the CPU reads or writes a texture / buffer: the GPU done with it.
    void waitIdle(uint32_t &lastUse) {
        if (lastUse == 0) return;
        if (g.inScene && lastUse == PendingSerial()) endScene();
        WaitSerial(lastUse);
    }

    void applyViewport() {
        const uint32_t w = g_sceneFramebuffer ? g_sceneFramebuffer->width : kDisplayWidth;
        const uint32_t h = g_sceneFramebuffer ? g_sceneFramebuffer->height : kDisplayHeight;
        if (viewportDirty) {
            RenderViewport v = viewportSet ? viewport : RenderViewport(0.0f, 0.0f, float(w), float(h));
            sceGxmSetViewport(g.ctx, v.x + v.width * 0.5f, v.width * 0.5f, v.y + v.height * 0.5f, -v.height * 0.5f,
                              v.minDepth, v.maxDepth - v.minDepth);
            viewportDirty = false;
        }
        if (scissorDirty) {
            int32_t l = 0, t = 0, r = int32_t(w), b = int32_t(h);
            if (scissorSet) {
                l = std::max(scissor.left, 0);
                t = std::max(scissor.top, 0);
                r = std::min(scissor.right, int32_t(w));
                b = std::min(scissor.bottom, int32_t(h));
            }
            if (r <= l || b <= t)
                sceGxmSetRegionClip(g.ctx, SCE_GXM_REGION_CLIP_ALL, 0, 0, 0, 0);
            else
                sceGxmSetRegionClip(g.ctx, SCE_GXM_REGION_CLIP_OUTSIDE, uint32_t(l), uint32_t(t), uint32_t(r - 1),
                                    uint32_t(b - 1));
            scissorDirty = false;
        }
    }

    void applyPipelineState(const GxmPipeline *p) {
        if (appliedStatePipeline == p) return;
        appliedStatePipeline = p;
        const bool hasDepth = g_sceneFramebuffer && g_sceneFramebuffer->depth;
        if (hasDepth && p->depthEnabled) {
            sceGxmSetFrontDepthFunc(g.ctx, DepthFunc(p->depthFunc));
            sceGxmSetFrontDepthWriteEnable(g.ctx, p->depthWrite ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED);
        } else {
            sceGxmSetFrontDepthFunc(g.ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
            sceGxmSetFrontDepthWriteEnable(g.ctx, SCE_GXM_DEPTH_WRITE_DISABLED);
        }
        if (hasDepth && p->stencilEnabled) {
            sceGxmSetFrontStencilFunc(g.ctx, StencilFunc(p->stencilFront.compareFunction), StencilOp(p->stencilFront.failOp),
                                      StencilOp(p->stencilFront.depthFailOp), StencilOp(p->stencilFront.passOp),
                                      p->stencilReadMask, p->stencilWriteMask);
            sceGxmSetFrontStencilRef(g.ctx, stencilRef);
        } else {
            sceGxmSetFrontStencilFunc(g.ctx, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                                      SCE_GXM_STENCIL_OP_KEEP, 0, 0);
        }
        // D3D's front face is clockwise in window space; the viewport's negative y scale keeps GXM's winding the same.
        SceGxmCullMode cull = SCE_GXM_CULL_NONE;
        if (p->cull == RenderCullMode::BACK)
            cull = p->front == RenderFrontFace::CLOCKWISE ? SCE_GXM_CULL_CCW : SCE_GXM_CULL_CW;
        else if (p->cull == RenderCullMode::FRONT)
            cull = p->front == RenderFrontFace::CLOCKWISE ? SCE_GXM_CULL_CW : SCE_GXM_CULL_CCW;
        sceGxmSetCullMode(g.ctx, cull);
    }

    // The 32-bit word at a byte offset of a bound constant set (set 5, 6, 7 -> 0, 1, 2).
    const uint8_t *constants(uint32_t which) const {
        const GxmDescriptorSet *s = constantSets[which];
        if (!s || !s->buffer || !s->buffer->data()) return nullptr;
        return s->buffer->data() + s->bufferOffset + constantOffsets[which];
    }

    const GxmTexture *TextureAt(uint32_t textureIndex) const {
        if (!textureSet || textureIndex >= textureSet->textures.size()) return nullptr;
        return textureSet->textures[textureIndex].texture;
    }

    void bindTexture(uint32_t unit, uint32_t textureIndex, uint32_t samplerIndex) {
        if (!textureSet || textureIndex >= textureSet->textures.size()) {
            LogLimited("bind_idx", "texture slot %u: index %u outside the heap", unit, textureIndex);
            return;
        }
        const GxmDescriptorSet::Tex &e = textureSet->textures[textureIndex];
        GxmTexture *t = e.texture;
        if (!t || !t->pixels || t->depth || !t->gxmOk || unit >= 16) {
            char key[48];
            snprintf(key, sizeof(key), "bind_%d_%d_%d", t ? int(t->desc.format) : -1, t ? int(t->depth) : -1,
                     t ? int(t->desc.dimension) : -1);
            LogLimited(key, "texture slot %u (heap %u) not bound: %s, format %d, %ux%u, dimension %d, depth %d, init %d",
                       unit, textureIndex, t ? "unusable" : "empty", t ? int(t->desc.format) : -1,
                       t ? t->desc.width : 0, t ? t->desc.height : 0, t ? int(t->desc.dimension) : -1,
                       t ? int(t->depth) : -1, t ? int(t->gxmOk) : -1);
            return;
        }
        SceGxmTexture tex = t->gxm;
        // Views: a different format of the same size, and component swizzles of 8-bit RGBA.
        if (e.viewFormat != RenderFormat::UNKNOWN && e.viewFormat != t->desc.format) {
            const FormatInfo vi = GetFormatInfo(e.viewFormat);
            if (vi.supported && vi.blockBytes == t->info.blockBytes && vi.compressed == t->info.compressed)
                sceGxmTextureSetFormat(&tex, vi.texture);
        }
        const RenderComponentMapping &m = e.mapping;
        if (m.r != RenderSwizzle::IDENTITY || m.g != RenderSwizzle::IDENTITY || m.b != RenderSwizzle::IDENTITY ||
            m.a != RenderSwizzle::IDENTITY) {
            const SceGxmTextureFormat base = SceGxmTextureFormat(sceGxmTextureGetFormat(&tex));
            if (base == SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR || base == SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB) {
                auto sw = [](RenderSwizzle s, RenderSwizzle id) { return s == RenderSwizzle::IDENTITY ? id : s; };
                const RenderSwizzle r = sw(m.r, RenderSwizzle::R), gg = sw(m.g, RenderSwizzle::G),
                                    b = sw(m.b, RenderSwizzle::B), a = sw(m.a, RenderSwizzle::A);
                const bool argb = base == SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB;
                if (r == RenderSwizzle::R && gg == RenderSwizzle::G && b == RenderSwizzle::B && a == RenderSwizzle::A)
                    ;  // identity, spelled out
                else if (r == RenderSwizzle::B && gg == RenderSwizzle::G && b == RenderSwizzle::R && a == RenderSwizzle::A)
                    sceGxmTextureSetFormat(&tex, argb ? SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR : SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ARGB);
                else if (r == RenderSwizzle::R && gg == RenderSwizzle::G && b == RenderSwizzle::B && a == RenderSwizzle::ONE)
                    sceGxmTextureSetFormat(&tex, argb ? SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1RGB : SCE_GXM_TEXTURE_FORMAT_X8U8U8U8_1BGR);
                else
                    LogLimited("swizzle", "texture swizzle %d %d %d %d is not handled", int(m.r), int(m.g), int(m.b), int(m.a));
            }
        }
        const GxmSampler *s = samplerSet && samplerIndex < samplerSet->samplers.size() ? samplerSet->samplers[samplerIndex]
                                                                                    : nullptr;
        SceGxmTextureFilter mag = SCE_GXM_TEXTURE_FILTER_LINEAR, min = SCE_GXM_TEXTURE_FILTER_LINEAR;
        SceGxmTextureAddrMode u = SCE_GXM_TEXTURE_ADDR_CLAMP, v = SCE_GXM_TEXTURE_ADDR_CLAMP;
        if (s) {
            mag = s->desc.magFilter == RenderFilter::NEAREST ? SCE_GXM_TEXTURE_FILTER_POINT : SCE_GXM_TEXTURE_FILTER_LINEAR;
            min = s->desc.minFilter == RenderFilter::NEAREST ? SCE_GXM_TEXTURE_FILTER_POINT : SCE_GXM_TEXTURE_FILTER_LINEAR;
            auto addr = [](RenderTextureAddressMode m) {
                switch (m) {
                case RenderTextureAddressMode::WRAP: return SCE_GXM_TEXTURE_ADDR_REPEAT;
                case RenderTextureAddressMode::MIRROR: return SCE_GXM_TEXTURE_ADDR_MIRROR;
                default: return SCE_GXM_TEXTURE_ADDR_CLAMP;
                }
            };
            u = addr(s->desc.addressU);
            v = addr(s->desc.addressV);
        }
        if (t->strided) {
            min = mag;  // strided textures have one filter
            u = v = SCE_GXM_TEXTURE_ADDR_CLAMP;
        } else {
            // GXM wraps and mirrors power-of-two sizes only.
            const bool pow2 = (t->desc.width & (t->desc.width - 1)) == 0 && (t->desc.height & (t->desc.height - 1)) == 0;
            if (!pow2) u = v = SCE_GXM_TEXTURE_ADDR_CLAMP;
            sceGxmTextureSetMinFilter(&tex, min);
        }
        sceGxmTextureSetMagFilter(&tex, mag);
        sceGxmTextureSetUAddrMode(&tex, u);
        sceGxmTextureSetVAddrMode(&tex, v);
        sceGxmSetFragmentTexture(g.ctx, unit, &tex);
        t->lastUse = PendingSerial();
    }

    void draw(uint32_t count, uint32_t instances, uint32_t first, bool indexed) {
        g_stats.draws++;
        if (!pipeline || !pipeline->resolve() || !beginScene()) {
            g_stats.skippedDraws++;
            return;
        }
        GxmPipeline *p = pipeline;
        if (g_traceFrames > 0 && p->ps && p->ps->host) {
            const UtilityPushData *u = reinterpret_cast<const UtilityPushData *>(push);
            Log("[trace]   host draw %s/%s: %u verts, scale %.4f %.4f translate %.4f %.4f, texture %u sampler %u, "
                "params %.3f %.3f, viewport %.0f %.0f %.0fx%.0f", p->vs ? p->vs->name.c_str() : "?", p->ps->name.c_str(),
                count, u->scale[0], u->scale[1], u->translate[0], u->translate[1], u->textureIndex, u->samplerIndex,
                u->param0, u->param1, viewport.x, viewport.y, viewport.width, viewport.height);
        }
        const GxmPipeline::Vertex *vp = p->vertexProgram(boundStride);
        if (!vp) {
            g_stats.skippedDraws++;
            return;
        }
        const bool colorTarget = g_sceneFramebuffer->color != nullptr;
        SceGxmFragmentProgram *fp = p->fragmentProgram(vp->gxp, colorTarget, false);
        if (!fp) {
            g_stats.skippedDraws++;
            return;
        }
        if (boundVertex != vp->program) {
            sceGxmSetVertexProgram(g.ctx, vp->program);
            boundVertex = vp->program;
        }
        if (boundFragment != fp) {
            sceGxmSetFragmentProgram(g.ctx, fp);
            boundFragment = fp;
        }
        applyPipelineState(p);
        applyViewport();

        // Streams.
        for (size_t i = 0; i < vp->streamSlots.size(); ++i) {
            const uint32_t slot = vp->streamSlots[i];
            const void *data = g.zeros.ptr;
            if (slot == UINT32_MAX) {
                data = g.corners.ptr;
            } else if (slot < kZeroStreamSlot && streams[slot].buffer && streams[slot].buffer->data()) {
                data = streams[slot].buffer->data() + streams[slot].offset;
                const_cast<GxmBuffer *>(streams[slot].buffer)->lastUse = PendingSerial();
            }
            sceGxmSetVertexStream(g.ctx, uint32_t(i), data);
        }

        // Constants and textures.
        if (p->hostPass || p->vs->host) {
            UtilityPushData u;
            std::memcpy(&u, push, sizeof(u));
            if (p->uSt) {
                void *buf = nullptr;
                sceGxmReserveVertexDefaultUniformBuffer(g.ctx, &buf);
                const float st[4] = {u.scale[0], u.scale[1], u.translate[0], u.translate[1]};
                SetUniform(buf, p->uSt, st);
            }
            if (p->uParams || p->uTexel) {
                void *buf = nullptr;
                sceGxmReserveFragmentDefaultUniformBuffer(g.ctx, &buf);
                const float params[4] = {u.param0, u.param1, 0.0f, 0.0f};
                SetUniform(buf, p->uParams, params);
                if (p->uTexel) {
                    const GxmTexture *t = TextureAt(u.textureIndex);
                    const float w = t ? float(t->desc.width) : 1.0f, h = t ? float(t->desc.height) : 1.0f;
                    const float texel[4] = {1.0f / w, 1.0f / h, u.translate[0], u.translate[1]};
                    SetUniform(buf, p->uTexel, texel);
                }
            }
            bindTexture(0, u.textureIndex, u.samplerIndex);
            if (u.param0 < -0.5f) {
                uint32_t ramp;
                std::memcpy(&ramp, &u.param1, 4);
                bindTexture(1, ramp, 1);  // kPointClampSamplerSlot
            }
        } else {
            const uint8_t *vsc = constants(0), *psc = constants(1), *shared = constants(2);
            if (vsc) sceGxmSetVertexUniformBuffer(g.ctx, 0, vsc);
            if (psc) sceGxmSetFragmentUniformBuffer(g.ctx, 0, psc);
            if (constantSets[0] && constantSets[0]->buffer) const_cast<GxmBuffer *>(constantSets[0]->buffer)->lastUse = PendingSerial();
            if (constantSets[1] && constantSets[1]->buffer) const_cast<GxmBuffer *>(constantSets[1]->buffer)->lastUse = PendingSerial();
            auto f32 = [&](uint32_t off) {
                float v;
                std::memcpy(&v, shared + off, 4);
                return v;
            };
            auto u32 = [&](uint32_t off) {
                uint32_t v;
                std::memcpy(&v, shared + off, 4);
                return v;
            };
            if ((shared && (p->uScreen0 || p->uScreen1)) || p->uBgra) {
                void *buf = nullptr;
                sceGxmReserveVertexDefaultUniformBuffer(g.ctx, &buf);
                if (p->uBgra && buf) {
                    float bgra[16];
                    for (uint32_t i = 0; i < 16; ++i) bgra[i] = (p->bgraMask >> i & 1) ? 1.0f : 0.0f;
                    sceGxmSetUniformDataF(buf, p->uBgra, 0, 16, bgra);
                }
                if (shared) {
                // SharedConstants (shader_common.h, RENUT_RECOMP): ScreenOffset 544, ScreenScale 568, ScreenSpace 968,
                // ViewportSize 1328.
                const float s0[4] = {f32(568), f32(572), f32(544), f32(548)};
                const float s1[4] = {f32(1328), f32(1332), u32(968) ? 1.0f : 0.0f, 0.0f};
                if (p->uScreen0) SetUniform(buf, p->uScreen0, s0);
                if (p->uScreen1) SetUniform(buf, p->uScreen1, s1);
                }
            }
            if (shared && p->uAlpha) {
                void *buf = nullptr;
                sceGxmReserveFragmentDefaultUniformBuffer(g.ctx, &buf);
                const float a[4] = {float(u32(556)), f32(552), 0.0f, 0.0f};  // AlphaTestFunc 556, AlphaThreshold 552
                SetUniform(buf, p->uAlpha, a);
            }
            if (shared) {
                for (uint32_t slot = 0, mask = p->ps->textureMask; mask; ++slot, mask >>= 1)
                    // The descriptor index carries the render scale code from bit 26 (Renut's kResolutionScaleShift).
                    if (mask & 1) bindTexture(slot, u32(4 * slot) & ((1u << 26) - 1), u32(384 + 4 * slot));
            }
        }

        // Primitive.
        SceGxmPrimitiveType prim;
        switch (p->topology) {
        case RenderPrimitiveTopology::TRIANGLE_STRIP: prim = SCE_GXM_PRIMITIVE_TRIANGLE_STRIP; break;
        case RenderPrimitiveTopology::LINE_LIST: prim = SCE_GXM_PRIMITIVE_LINES; break;
        case RenderPrimitiveTopology::POINT_LIST: prim = SCE_GXM_PRIMITIVE_POINTS; break;
        case RenderPrimitiveTopology::TRIANGLE_LIST: prim = SCE_GXM_PRIMITIVE_TRIANGLES; break;
        default:
            LogLimited("topology", "primitive topology %d is not drawn", int(p->topology));
            g_stats.skippedDraws++;
            return;
        }
        const void *indices;
        SceGxmIndexFormat ifmt;
        if (indexed) {
            if (!indexBuffer || !indexBuffer->data()) {
                g_stats.skippedDraws++;
                return;
            }
            const bool u32 = indexFormat == RenderFormat::R32_UINT;
            ifmt = u32 ? SCE_GXM_INDEX_FORMAT_U32 : SCE_GXM_INDEX_FORMAT_U16;
            indices = indexBuffer->data() + indexOffset + size_t(first) * (u32 ? 4 : 2);
            const_cast<GxmBuffer *>(indexBuffer)->lastUse = PendingSerial();
        } else if (first + count <= kRamp16Count) {
            ifmt = SCE_GXM_INDEX_FORMAT_U16;
            indices = reinterpret_cast<const uint16_t *>(g.ramp16.ptr) + first;
        } else {
            const uint32_t *r = Ramp32(first + count);
            if (!r) return;
            ifmt = SCE_GXM_INDEX_FORMAT_U32;
            indices = r + first;
        }
        int r;
        if (instances > 1)
            r = sceGxmDrawInstanced(g.ctx, prim, ifmt, indices, count * instances, count);
        else
            r = sceGxmDraw(g.ctx, prim, ifmt, indices, count);
        if (r < 0) LogLimited("draw", "sceGxmDraw failed: 0x%08X", unsigned(r));
    }

    // A quad over rects (or the whole target) with the clear pipeline.
    void clearQuads(const RenderRect *rects, uint32_t rectsCount, bool color, const float rgba[4], bool clearDepth,
                    float depth, bool clearStencil, uint32_t stencil) {
        if (!beginScene() || !g_clearPipeline || !g_clearPipeline->resolve()) return;
        GxmPipeline *p = g_clearPipeline.get();
        const uint32_t noStride[17] = {};
        const GxmPipeline::Vertex *vp = p->vertexProgram(noStride);
        SceGxmFragmentProgram *fp = vp ? p->fragmentProgram(vp->gxp, true, !color) : nullptr;
        if (!fp) return;
        const float w = float(g_sceneFramebuffer->width), h = float(g_sceneFramebuffer->height);
        const uint32_t n = rectsCount ? rectsCount : 1;
        auto *verts = reinterpret_cast<float *>(TransientAlloc(n * 4 * 8));
        if (!verts) return;
        for (uint32_t i = 0; i < n; ++i) {
            float l = -1.0f, t = 1.0f, r = 1.0f, b = -1.0f;
            if (rectsCount) {
                l = rects[i].left / w * 2.0f - 1.0f;
                r = rects[i].right / w * 2.0f - 1.0f;
                t = 1.0f - rects[i].top / h * 2.0f;
                b = 1.0f - rects[i].bottom / h * 2.0f;
            }
            const float q[8] = {l, t, r, t, l, b, r, b};
            std::memcpy(verts + i * 8, q, sizeof(q));
        }
        sceGxmSetVertexProgram(g.ctx, vp->program);
        sceGxmSetFragmentProgram(g.ctx, fp);
        boundVertex = vp->program;
        boundFragment = fp;
        appliedStatePipeline = nullptr;
        sceGxmSetViewport(g.ctx, w * 0.5f, w * 0.5f, h * 0.5f, -h * 0.5f, 0.0f, 1.0f);
        sceGxmSetRegionClip(g.ctx, SCE_GXM_REGION_CLIP_OUTSIDE, 0, 0, uint32_t(w) - 1, uint32_t(h) - 1);
        viewportDirty = scissorDirty = true;
        sceGxmSetCullMode(g.ctx, SCE_GXM_CULL_NONE);
        const bool hasDepth = g_sceneFramebuffer->depth != nullptr;
        sceGxmSetFrontDepthFunc(g.ctx, SCE_GXM_DEPTH_FUNC_ALWAYS);
        sceGxmSetFrontDepthWriteEnable(g.ctx, hasDepth && clearDepth ? SCE_GXM_DEPTH_WRITE_ENABLED : SCE_GXM_DEPTH_WRITE_DISABLED);
        if (hasDepth && clearStencil) {
            sceGxmSetFrontStencilFunc(g.ctx, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_REPLACE, SCE_GXM_STENCIL_OP_REPLACE,
                                      SCE_GXM_STENCIL_OP_REPLACE, 0xFF, 0xFF);
            sceGxmSetFrontStencilRef(g.ctx, stencil);
        } else {
            sceGxmSetFrontStencilFunc(g.ctx, SCE_GXM_STENCIL_FUNC_ALWAYS, SCE_GXM_STENCIL_OP_KEEP, SCE_GXM_STENCIL_OP_KEEP,
                                      SCE_GXM_STENCIL_OP_KEEP, 0, 0);
        }
        for (uint32_t i = 0; i < n; ++i) {
            void *buf = nullptr;
            const SceGxmProgramParameter *uz = sceGxmProgramFindParameterByName(vp->gxp, "u_z");
            const SceGxmProgramParameter *uc = sceGxmProgramFindParameterByName(p->psVariant->program, "u_color");
            if (uz) {
                sceGxmReserveVertexDefaultUniformBuffer(g.ctx, &buf);
                const float z[4] = {depth, 0.0f, 0.0f, 0.0f};
                SetUniform(buf, uz, z);
            }
            if (uc) {
                sceGxmReserveFragmentDefaultUniformBuffer(g.ctx, &buf);
                const float zero[4] = {};
                SetUniform(buf, uc, color ? rgba : zero);
            }
            sceGxmSetVertexStream(g.ctx, 0, verts + i * 8);
            sceGxmDraw(g.ctx, SCE_GXM_PRIMITIVE_TRIANGLE_STRIP, SCE_GXM_INDEX_FORMAT_U16, g.ramp16.ptr, 4);
        }
    }

    void begin() override { ops.clear(); }
    void end() override {}
    void barriers(RenderBarrierStages, const RenderBufferBarrier *, uint32_t, const RenderTextureBarrier *, uint32_t) override {}
    void dispatch(uint32_t, uint32_t, uint32_t) override { LogLimited("dispatch", "compute dispatches are not run on GXM"); }
    void traceRays(uint32_t, uint32_t, uint32_t, RenderBufferReference, const RenderShaderBindingGroupsInfo &) override {}
    void drawInstanced(uint32_t vertexCount, uint32_t instanceCount, uint32_t startVertex, uint32_t) override {
        GXM_RECORD([=, this] { drawInstanced(vertexCount, instanceCount, startVertex, 0); });
        draw(vertexCount, instanceCount, startVertex, false);
    }
    void drawIndexedInstanced(uint32_t indexCount, uint32_t instanceCount, uint32_t startIndex, int32_t baseVertex,
                              uint32_t) override {
        GXM_RECORD([=, this] { drawIndexedInstanced(indexCount, instanceCount, startIndex, baseVertex, 0); });
        if (baseVertex != 0) LogLimited("basevertex", "base vertex %d is not applied", baseVertex);
        draw(indexCount, instanceCount, startIndex, true);
    }
    void setPipeline(const RenderPipeline *p) override {
        GXM_RECORD([=, this] { setPipeline(p); });
        pipeline = const_cast<GxmPipeline *>(static_cast<const GxmPipeline *>(p)); }
    void setComputePipelineLayout(const RenderPipelineLayout *) override {}
    void setComputePushConstants(uint32_t, const void *, uint32_t, uint32_t) override {}
    void setComputeDescriptorSet(RenderDescriptorSet *, uint32_t) override {}
    void setGraphicsPipelineLayout(const RenderPipelineLayout *) override {}
    void setGraphicsPushConstants(uint32_t, const void *data, uint32_t offset, uint32_t size) override {
        if (!replaying) {
            std::vector<uint8_t> copy(static_cast<const uint8_t *>(data), static_cast<const uint8_t *>(data) + size);
            ops.emplace_back([this, offset, copy = std::move(copy)] {
                setGraphicsPushConstants(0, copy.data(), offset, uint32_t(copy.size()));
            });
            return;
        }
        if (offset < sizeof(push)) std::memcpy(push + offset, data, std::min<size_t>(size, sizeof(push) - offset));
    }
    void bindSet(RenderDescriptorSet *set) {
        auto *s = static_cast<GxmDescriptorSet *>(set);
        if (!s) return;
        if (s->samplerSet) samplerSet = s;
        if (s->textureSet) textureSet = s;
    }
    void setGraphicsDescriptorSet(RenderDescriptorSet *set, uint32_t) override {
        GXM_RECORD([=, this] { bindSet(set); });
        bindSet(set);
    }
    void setGraphicsDescriptorSetDynamic(RenderDescriptorSet *set, uint32_t setIndex, const uint32_t *offsets,
                                         uint32_t count) override {
        if (!replaying) {
            const uint32_t offset = count ? offsets[0] : 0;
            ops.emplace_back([=, this] { setGraphicsDescriptorSetDynamic(set, setIndex, &offset, 1); });
            return;
        }
        if (setIndex >= 5 && setIndex <= 7) {
            constantSets[setIndex - 5] = static_cast<GxmDescriptorSet *>(set);
            constantOffsets[setIndex - 5] = count ? offsets[0] : 0;
        } else {
            bindSet(set);
        }
    }
    void setGraphicsRootDescriptor(RenderBufferReference, uint32_t) override {}
    void setRaytracingPipelineLayout(const RenderPipelineLayout *) override {}
    void setRaytracingPushConstants(uint32_t, const void *, uint32_t, uint32_t) override {}
    void setRaytracingDescriptorSet(RenderDescriptorSet *, uint32_t) override {}
    void setIndexBuffer(const RenderIndexBufferView *view) override {
        if (!replaying) {
            const bool has = view != nullptr;
            const RenderIndexBufferView v = has ? *view : RenderIndexBufferView();
            ops.emplace_back([=, this] { setIndexBuffer(has ? &v : nullptr); });
            return;
        }
        indexBuffer = view ? static_cast<const GxmBuffer *>(view->buffer.ref) : nullptr;
        indexOffset = view ? view->buffer.offset : 0;
        indexFormat = view ? view->format : RenderFormat::R16_UINT;
    }
    void setVertexBuffers(uint32_t startSlot, const RenderVertexBufferView *views, uint32_t viewCount,
                          const RenderInputSlot *inputSlots) override {
        if (!replaying) {
            std::vector<RenderVertexBufferView> v(views, views + viewCount);
            std::vector<RenderInputSlot> sl;
            if (inputSlots) sl.assign(inputSlots, inputSlots + viewCount);
            ops.emplace_back([this, startSlot, v = std::move(v), sl = std::move(sl)] {
                setVertexBuffers(startSlot, v.data(), uint32_t(v.size()), sl.empty() ? nullptr : sl.data());
            });
            return;
        }
        for (uint32_t i = 0; i < viewCount; ++i) {
            const uint32_t slot = inputSlots ? inputSlots[i].index : startSlot + i;
            if (slot > 16) continue;
            streams[slot].buffer = static_cast<const GxmBuffer *>(views[i].buffer.ref);
            streams[slot].offset = views[i].buffer.offset;
            if (inputSlots) boundStride[slot] = inputSlots[i].stride;
        }
    }
    void setViewports(const RenderViewport *vps, uint32_t count) override {
        if (!count) return;
        if (!replaying) {
            const RenderViewport v = vps[0];
            ops.emplace_back([=, this] { setViewports(&v, 1); });
            return;
        }
        viewport = vps[0];
        viewportSet = true;
        viewportDirty = true;
    }
    void setScissors(const RenderRect *rects, uint32_t count) override {
        if (!count) return;
        if (!replaying) {
            const RenderRect r = rects[0];
            ops.emplace_back([=, this] { setScissors(&r, 1); });
            return;
        }
        scissor = rects[0];
        scissorSet = true;
        scissorDirty = true;
    }
    void setFramebuffer(const RenderFramebuffer *fb) override {
        GXM_RECORD([=, this] { setFramebuffer(fb); });
        framebuffer = const_cast<GxmFramebuffer *>(static_cast<const GxmFramebuffer *>(fb));
        // The scene stays open until something else is drawn: a framebuffer bound and unbound again keeps it.
        if (framebuffer && g.inScene && g_sceneFramebuffer != framebuffer) endScene();
        viewportSet = scissorSet = false;
        viewportDirty = scissorDirty = true;
    }
    void setDepthBias(float, float, float) override {}
    void clearColor(uint32_t, RenderColor c, const RenderRect *rects, uint32_t rectsCount) override {
        if (!replaying) {
            std::vector<RenderRect> r(rects, rects + (rects ? rectsCount : 0));
            ops.emplace_back([this, c, r = std::move(r)] { clearColor(0, c, r.empty() ? nullptr : r.data(), uint32_t(r.size())); });
            return;
        }
        g_stats.clears++;
        const float rgba[4] = {c.r, c.g, c.b, c.a};
        clearQuads(rects, rectsCount, true, rgba, false, 0.0f, false, 0);
    }
    void clearDepthStencil(bool clearDepth, bool clearStencil, float depthValue, uint32_t stencilValue,
                           const RenderRect *rects, uint32_t rectsCount) override {
        if (!replaying) {
            std::vector<RenderRect> r(rects, rects + (rects ? rectsCount : 0));
            ops.emplace_back([=, this, r = std::move(r)] {
                clearDepthStencil(clearDepth, clearStencil, depthValue, stencilValue, r.empty() ? nullptr : r.data(),
                                  uint32_t(r.size()));
            });
            return;
        }
        g_stats.clears++;
        if (!framebuffer || !framebuffer->depth) return;
        const float rgba[4] = {};
        clearQuads(rects, rectsCount, false, rgba, clearDepth, depthValue, clearStencil, stencilValue);
    }
    void copyBufferRegion(RenderBufferReference dst, RenderBufferReference src, uint64_t size) override {
        GXM_RECORD([=, this] { copyBufferRegion(dst, src, size); });
        g_stats.copies++;
        auto *d = static_cast<GxmBuffer *>(const_cast<RenderBuffer *>(dst.ref));
        auto *s = static_cast<const GxmBuffer *>(src.ref);
        if (!d || !s || !d->data() || !s->data() || dst.offset + size > d->desc.size || src.offset + size > s->desc.size)
            return;
        waitIdle(d->lastUse);
        std::memmove(d->data() + dst.offset, s->data() + src.offset, size_t(size));
        g_stats.cpuCopyBytes += size;
    }
    void copyTextureRegion(const RenderTextureCopyLocation &dstLoc, const RenderTextureCopyLocation &srcLoc, uint32_t dstX,
                           uint32_t dstY, uint32_t, const RenderBox *srcBox) override {
        if (!replaying) {
            const bool hasBox = srcBox != nullptr;
            const RenderBox box = hasBox ? *srcBox : RenderBox();
            ops.emplace_back([=, this] { copyTextureRegion(dstLoc, srcLoc, dstX, dstY, 0, hasBox ? &box : nullptr); });
            return;
        }
        g_stats.copies++;
        if (dstLoc.type == RenderTextureCopyType::SUBRESOURCE && srcLoc.type == RenderTextureCopyType::PLACED_FOOTPRINT) {
            auto *t = static_cast<GxmTexture *>(const_cast<RenderTexture *>(dstLoc.texture));
            auto *b = static_cast<const GxmBuffer *>(srcLoc.buffer);
            if (!t || !b || !t->pixels || !b->data() || t->depth) return;
            if (dstLoc.subresource.mipLevel != 0 || dstLoc.subresource.arrayIndex != 0) return;  // one level, one slice
            const auto &fp = srcLoc.placedFootprint;
            const uint32_t block = t->info.compressed ? 4 : 1;
            uint32_t left = 0, top = 0, right = fp.width, bottom = fp.height;
            if (srcBox) {
                left = uint32_t(srcBox->left);
                top = uint32_t(srcBox->top);
                right = uint32_t(srcBox->right);
                bottom = uint32_t(srcBox->bottom);
            }
            const uint32_t srcRowBytes = (fp.rowWidth / block) * t->info.blockBytes;
            const uint32_t copyBytes = ((right - left + block - 1) / block) * t->info.blockBytes;
            const uint32_t rows = (bottom - top + block - 1) / block;
            const uint8_t *src = b->data() + fp.offset + (top / block) * srcRowBytes + (left / block) * t->info.blockBytes;
            const uint32_t dx = (dstX / block) * t->info.blockBytes, dy = dstY / block;
            if (dy + rows > t->height || dx + copyBytes > t->stride) {
                LogLimited("upload", "texture upload outside the texture (%ux%u at %u,%u into %ux%u)", right - left,
                           bottom - top, dstX, dstY, t->desc.width, t->desc.height);
                return;
            }
            waitIdle(t->lastUse);
            for (uint32_t y = 0; y < rows; ++y)
                std::memcpy(t->pixels + size_t(dy + y) * t->stride + dx, src + size_t(y) * srcRowBytes, copyBytes);
            t->gpuWritten = false;
            g_stats.cpuCopyBytes += size_t(rows) * copyBytes;
            return;
        }
        if (dstLoc.type == RenderTextureCopyType::PLACED_FOOTPRINT && srcLoc.type == RenderTextureCopyType::SUBRESOURCE) {
            auto *t = static_cast<GxmTexture *>(const_cast<RenderTexture *>(srcLoc.texture));
            auto *b = static_cast<GxmBuffer *>(const_cast<RenderBuffer *>(dstLoc.buffer));
            if (!t || !b || !t->pixels || !b->data() || t->depth || t->info.compressed) return;
            waitIdle(t->lastUse);
            const auto &fp = dstLoc.placedFootprint;
            uint32_t left = 0, top = 0, right = std::min(fp.width, t->desc.width), bottom = std::min(fp.height, t->desc.height);
            if (srcBox) {
                left = uint32_t(srcBox->left);
                top = uint32_t(srcBox->top);
                right = uint32_t(srcBox->right);
                bottom = uint32_t(srcBox->bottom);
            }
            const uint32_t bpp = t->info.blockBytes;
            for (uint32_t y = top; y < bottom; ++y) {
                uint8_t *dst = b->data() + fp.offset + size_t(y - top + dstY) * fp.rowWidth * bpp + size_t(dstX) * bpp;
                std::memcpy(dst, t->pixels + size_t(y) * t->stride + size_t(left) * bpp, size_t(right - left) * bpp);
            }
            g_stats.cpuCopyBytes += size_t(bottom - top) * (right - left) * bpp;
            return;
        }
        if (dstLoc.type == RenderTextureCopyType::SUBRESOURCE && srcLoc.type == RenderTextureCopyType::SUBRESOURCE) {
            auto *d = static_cast<GxmTexture *>(const_cast<RenderTexture *>(dstLoc.texture));
            auto *s = static_cast<GxmTexture *>(const_cast<RenderTexture *>(srcLoc.texture));
            copyTextureToTexture(d, s, dstX, dstY, srcBox);
            return;
        }
        LogLimited("copytype", "texture copy kind %d <- %d is not handled", int(dstLoc.type), int(srcLoc.type));
    }
    void copyTextureToTexture(GxmTexture *d, GxmTexture *s, uint32_t dstX, uint32_t dstY, const RenderBox *box) {
        if (!d || !s || !d->pixels || !s->pixels || d->depth || s->depth) return;
        if (d->info.blockBytes != s->info.blockBytes || d->info.compressed != s->info.compressed) {
            LogLimited("copyfmt", "texture copy between formats %d and %d is not handled", int(s->desc.format),
                       int(d->desc.format));
            return;
        }
        waitIdle(s->lastUse);
        waitIdle(d->lastUse);
        const uint32_t block = s->info.compressed ? 4 : 1;
        uint32_t left = 0, top = 0, right = s->desc.width, bottom = s->desc.height;
        if (box) {
            left = uint32_t(box->left);
            top = uint32_t(box->top);
            right = uint32_t(box->right);
            bottom = uint32_t(box->bottom);
        }
        right = std::min(right, s->desc.width);
        bottom = std::min(bottom, s->desc.height);
        const uint32_t rows = std::min((bottom - top + block - 1) / block, d->height - std::min(d->height, dstY / block));
        const uint32_t bytes = std::min(((right - left + block - 1) / block) * s->info.blockBytes,
                                        d->stride - std::min(d->stride, (dstX / block) * d->info.blockBytes));
        for (uint32_t y = 0; y < rows; ++y)
            std::memcpy(d->pixels + size_t(dstY / block + y) * d->stride + (dstX / block) * d->info.blockBytes,
                        s->pixels + size_t(top / block + y) * s->stride + (left / block) * s->info.blockBytes, bytes);
        g_stats.cpuCopyBytes += size_t(rows) * bytes;
    }
    void copyBuffer(const RenderBuffer *dst, const RenderBuffer *src) override {
        GXM_RECORD([=, this] { copyBuffer(dst, src); });
        g_stats.copies++;
        auto *d = static_cast<GxmBuffer *>(const_cast<RenderBuffer *>(dst));
        auto *s = static_cast<const GxmBuffer *>(src);
        if (!d || !s || !d->data() || !s->data()) return;
        waitIdle(d->lastUse);
        std::memcpy(d->data(), s->data(), size_t(std::min(d->desc.size, s->desc.size)));
    }
    void copyTexture(const RenderTexture *dst, const RenderTexture *src) override {
        GXM_RECORD([=, this] { copyTexture(dst, src); });
        g_stats.copies++;
        copyTextureToTexture(static_cast<GxmTexture *>(const_cast<RenderTexture *>(dst)),
                             static_cast<GxmTexture *>(const_cast<RenderTexture *>(src)), 0, 0, nullptr);
    }
    void resolveTexture(const RenderTexture *dst, const RenderTexture *src) override { copyTexture(dst, src); }
    void resolveTextureRegion(const RenderTexture *dst, uint32_t dstX, uint32_t dstY, const RenderTexture *src,
                              const RenderRect *srcRect, RenderResolveMode mode) override {
        if (!replaying) {
            const bool has = srcRect != nullptr;
            const RenderRect r = has ? *srcRect : RenderRect();
            ops.emplace_back([=, this] { resolveTextureRegion(dst, dstX, dstY, src, has ? &r : nullptr, mode); });
            return;
        }
        g_stats.copies++;
        RenderBox box;
        const RenderBox *b = nullptr;
        if (srcRect) {
            box = RenderBox(srcRect->left, srcRect->top, srcRect->right, srcRect->bottom);
            b = &box;
        }
        copyTextureToTexture(static_cast<GxmTexture *>(const_cast<RenderTexture *>(dst)),
                             static_cast<GxmTexture *>(const_cast<RenderTexture *>(src)), dstX, dstY, b);
    }
    void buildBottomLevelAS(const RenderAccelerationStructure *, RenderBufferReference, const RenderBottomLevelASBuildInfo &) override {}
    void buildTopLevelAS(const RenderAccelerationStructure *, RenderBufferReference, RenderBufferReference,
                         const RenderTopLevelASBuildInfo &) override {}
    void discardTexture(const RenderTexture *) override {}
    void resetQueryPool(const RenderQueryPool *, uint32_t, uint32_t) override {}
    void writeTimestamp(const RenderQueryPool *, uint32_t) override {}
};


// ---- swap chain --------------------------------------------------------------------------------------------------

struct GxmSwapChain : RenderSwapChain {
    RenderSwapChainDesc desc;
    std::vector<std::unique_ptr<GxmTexture>> textures;
    uint32_t next = 0;
    uint32_t last = UINT32_MAX;
    bool vsync = true;

    explicit GxmSwapChain(const RenderSwapChainDesc &d) : desc(d) {
        InitGxm();
        const uint32_t count = std::max(d.textureCount ? d.textureCount : 2u, 2u);
        for (uint32_t i = 0; i < count; ++i) {
            auto t = std::make_unique<GxmTexture>();
            t->desc = RenderTextureDesc::Texture(RenderTextureDimension::TEXTURE_2D, kDisplayWidth, kDisplayHeight, 1, 1, 1,
                                                 d.format, RenderTextureFlag::RENDER_TARGET);
            t->info = GetFormatInfo(RenderFormat::R8G8B8A8_UNORM);
            t->renderTarget = true;
            t->swapchain = true;
            t->stride = kDisplayStride * 4;
            t->height = kDisplayHeight;
            // CDRAM, 256 KB aligned, as the display requires.
            t->mem = GpuAllocate(kDisplayStride * kDisplayHeight * 4, 256 * 1024, true);
            if (!t->mem.ptr) {
                Log("framebuffer %u: no CDRAM", i);
                break;
            }
            std::memset(t->mem.ptr, 0, kDisplayStride * kDisplayHeight * 4);
            t->pixels = t->mem.ptr;
            t->gxmOk = sceGxmTextureInitLinearStrided(&t->gxm, t->pixels, SCE_GXM_TEXTURE_FORMAT_U8U8U8U8_ABGR,
                                                      kDisplayWidth, kDisplayHeight, t->stride) >= 0;
            sceGxmSyncObjectCreate(&t->sync);
            textures.push_back(std::move(t));
        }
    }
    bool present(uint32_t textureIndex, RenderCommandSemaphore **, uint32_t) override {
        if (textureIndex >= textures.size()) return false;
        EndScene();
        GxmTexture *t = textures[textureIndex].get();
        DisplayCallbackData data{t->pixels, vsync};
        SceGxmSyncObject *old = last < textures.size() ? textures[last]->sync : t->sync;
        const int r = sceGxmDisplayQueueAddEntry(old, t->sync, &data);
        if (r < 0) LogLimited("present", "sceGxmDisplayQueueAddEntry failed: 0x%08X", unsigned(r));
        last = textureIndex;
        g_stats.presents++;
        if (g_traceFrames > 0 && --g_traceFrames == 0) Log("[trace] done");
        if (g_stats.presents == 4800) {
            g_traceFrames = 2;
            Log("[trace] frames 4800-4801:");
        }
        NewFrameRenderTargets();
        TransientNextFrame();
        ProcessDeferred();
        if (g_stats.presents % 600 == 0) {
            const struct mallinfo mi = mallinfo();  // newlib heap (_newlib_heap_size_user): headroom for the host side
            Log("[gxm] %llu presents: %llu draws (%llu skipped), %llu scenes, %llu clears, %llu copies (%.1f MB by the CPU), "
                "%llu GPU waits (%.1f ms), %llu compiles (%llu ms), %llu GXP from the cache, buffers %.1f MB, textures "
                "%.1f MB, %llu memblock fallbacks; host heap %.1f MB in use, %.1f MB taken from the system",
                (unsigned long long)g_stats.presents.load(), (unsigned long long)g_stats.draws.load(),
                (unsigned long long)g_stats.skippedDraws.load(), (unsigned long long)g_stats.scenes.load(),
                (unsigned long long)g_stats.clears.load(), (unsigned long long)g_stats.copies.load(),
                g_stats.cpuCopyBytes.load() / 1048576.0, (unsigned long long)g_stats.waits.load(),
                g_stats.waitUs.load() / 1000.0, (unsigned long long)g_stats.compiles.load(),
                (unsigned long long)g_stats.compileMs.load(), (unsigned long long)g_stats.gxpCacheHits.load(),
                g_stats.bufferBytes.load() / 1048576.0, g_stats.textureBytes.load() / 1048576.0,
                (unsigned long long)g_stats.heapFallbacks.load(), mi.uordblks / 1048576.0, mi.arena / 1048576.0);
            {
                // The system's own count of free memory: the leak check of a long session on the console.
                SceKernelFreeMemorySizeInfo fm{};
                fm.size = sizeof(fm);
                if (sceKernelGetFreeMemorySize(&fm) >= 0)
                    Log("[mem] free: user %.1f MB, CDRAM %.1f MB, phycont %.1f MB", fm.size_user / 1048576.0,
                        fm.size_cdram / 1048576.0, fm.size_phycont / 1048576.0);
            }
            if (RexVitaHeapReport) {
                char report[1024];
                RexVitaHeapReport(report, sizeof(report), 14);
                Log("[heap] %s", report);
            }
            if (RexVitaThreadReport) {
                char report[1024];
                RexVitaThreadReport(report, sizeof(report));
                Log("[cpu] %s", report);
            }
        }
        return r >= 0;
    }
    void wait() override {}
    bool resize() override { return true; }
    bool needsResize() const override { return false; }
    void setVsyncEnabled(bool enabled) override { vsync = enabled; }
    bool isVsyncEnabled() const override { return vsync; }
    uint32_t getWidth() const override { return kDisplayWidth; }
    uint32_t getHeight() const override { return kDisplayHeight; }
    RenderTexture *getTexture(uint32_t i) override { return i < textures.size() ? textures[i].get() : nullptr; }
    uint32_t getTextureCount() const override { return uint32_t(textures.size()); }
    bool acquireTexture(RenderCommandSemaphore *, uint32_t *textureIndex) override {
        if (textures.empty()) return false;
        // The display queue keeps the scene rendering into an image from starting while it is shown.
        *textureIndex = next;
        next = (next + 1) % uint32_t(textures.size());
        return true;
    }
    RenderWindow getWindow() const override { return desc.renderWindow; }
    bool isEmpty() const override { return textures.empty(); }
    uint32_t getRefreshRate() const override { return 60; }
};

struct GxmCommandQueue : RenderCommandQueue {
    std::unique_ptr<RenderCommandList> createCommandList() override { return std::make_unique<GxmCommandList>(); }
    std::unique_ptr<RenderSwapChain> createSwapChain(const RenderSwapChainDesc &desc) override {
        return std::make_unique<GxmSwapChain>(desc);
    }
    void executeCommandLists(const RenderCommandList **lists, uint32_t count, RenderCommandSemaphore **, uint32_t,
                             RenderCommandSemaphore **, uint32_t, RenderCommandFence *fence) override {
        for (uint32_t i = 0; i < count; ++i)
            if (lists[i]) const_cast<GxmCommandList *>(static_cast<const GxmCommandList *>(lists[i]))->replay();
        if (fence) static_cast<GxmCommandFence *>(fence)->serial = g.inScene ? PendingSerial() : g.sceneSerial;
    }
    void waitForCommandFence(RenderCommandFence *fence) override {
        auto *f = static_cast<GxmCommandFence *>(fence);
        if (!f || !f->serial) return;
        if (g.inScene && f->serial == PendingSerial()) EndScene();
        WaitSerial(f->serial);
    }
};

struct GxmPool : RenderPool {
    std::unique_ptr<RenderBuffer> createBuffer(const RenderBufferDesc &desc) override {
        return std::make_unique<GxmBuffer>(desc);
    }
    std::unique_ptr<RenderTexture> createTexture(const RenderTextureDesc &desc) override {
        return std::make_unique<GxmTexture>(desc);
    }
};

// ---- device ------------------------------------------------------------------------------------------------------

std::unique_ptr<GxmShader> HostShader(const char *name) {
    const uint64_t hash = Fnv64(name, strlen(name));
    const HostCg *found = nullptr;
    for (const HostCg &h : kHostShaders)
        if (std::strcmp(h.name, name) == 0) found = &h;
    return ShaderHandle(hash, found ? found->stage : 0, true, [&](ShaderCore &c) {
        c.name = name;
        if (found) {
            c.cg = found->cg;
            c.valid = true;
            if (found->stage == 1 && std::strstr(found->cg, "TEXUNIT0")) c.textureMask = 1;
        } else {
            LogLimited(name, "host shader %s has no Cg version: its passes are not drawn", name);
        }
    });
}

}  // namespace
}  // namespace plume

// shader_cache_vita.cpp (Renut's side): the pack's records in turn. Weak: plume alone links without it.
const void *VitaShaderRecordAt(uint32_t index, uint32_t *size) __attribute__((weak));

namespace plume {
namespace {

// Every shader compiled (or read from the GXP cache) and registered once, at the start: libshacccg is then unloaded,
// which gives its memory back to the game (it no longer fits mid-game), and no draw waits for a compile.
void PrecompileShaders() {
    const uint64_t t0 = sceKernelGetProcessTimeWide();
    std::vector<std::unique_ptr<GxmShader>> handles;  // the cores stay (g_shaderCores)
    uint32_t n = 0, failed = 0;
    for (const HostCg &h : kHostShaders) {
        handles.push_back(HostShader(h.name));
        ++n;
        if (!handles.back()->core->get(0)) ++failed;
    }
    if (VitaShaderRecordAt) {
        uint32_t size = 0;
        for (uint32_t i = 0; const void *record = VitaShaderRecordAt(i, &size); ++i) {
            if (size <= sizeof(PackShader)) continue;
            PackShader h;
            std::memcpy(&h, record, sizeof(h));
            handles.push_back(ShaderHandle(h.hash, h.stage, false, [&](ShaderCore &c) {
                c.textureMask = h.textureMask;
                c.inputMask = h.inputMask;
                const char *text = static_cast<const char *>(record) + sizeof(h);
                c.cg.assign(text, strnlen(text, h.bytes));
                c.valid = !c.cg.empty();
                char name[24];
                snprintf(name, sizeof(name), "%s_%016llx", h.stage ? "ps" : "vs", (unsigned long long)h.hash);
                c.name = name;
            }));
            ++n;
            if (!handles.back()->core->get(0)) ++failed;
        }
    }
    const bool compiled = g_sharkReady;
    if (g_sharkReady) {
        shark_end();
        g_sharkReady = false;
    }
    Log("%u shaders ready in %llu ms (%u compiled, %u from the GXP cache, %u unusable)%s", n,
        (unsigned long long)((sceKernelGetProcessTimeWide() - t0) / 1000), unsigned(g_stats.compiles),
        unsigned(g_stats.gxpCacheHits), failed, compiled ? "; libshacccg unloaded" : "");
}

struct GxmDevice : RenderDevice {
    RenderDeviceCapabilities capabilities;
    RenderDeviceDescription description;

    GxmDevice() {
        capabilities.maxTextureSize = 4096;
        capabilities.uma = true;
        description.name = "PS Vita SGX543MP4+ (plume GXM, milestone 2)";
        description.type = RenderDeviceType::INTEGRATED;
        InitGxm();
        g_clearPipeline = std::make_unique<GxmPipeline>();
        static std::unique_ptr<GxmShader> clearVs = HostShader("gxm_clear_vs"), clearPs = HostShader("gxm_clear_ps");
        g_clearPipeline->vs = clearVs->core;
        g_clearPipeline->ps = clearPs->core;
        g_clearPipeline->hostPass = true;
        g_clearPipeline->colorFormat = RenderFormat::R8G8B8A8_UNORM;
        PrecompileShaders();
    }
    std::unique_ptr<RenderDescriptorSet> createDescriptorSet(const RenderDescriptorSetDesc &desc) override {
        return std::make_unique<GxmDescriptorSet>(desc);
    }
    std::unique_ptr<RenderShader> createShader(const void *data, uint64_t size, const char *entry,
                                               RenderShaderFormat) override {
        if (entry && std::strcmp(entry, "host") == 0 && data)
            return HostShader(std::string(static_cast<const char *>(data), size_t(size)).c_str());
        if (!data || size <= sizeof(PackShader)) return ShaderHandle(0, 0, false, [](ShaderCore &) {});
        PackShader h;
        std::memcpy(&h, data, sizeof(h));
        return ShaderHandle(h.hash, h.stage, false, [&](ShaderCore &c) {
            c.textureMask = h.textureMask;
            c.inputMask = h.inputMask;
            const char *text = static_cast<const char *>(data) + sizeof(h);
            c.cg.assign(text, strnlen(text, h.bytes));
            c.valid = !c.cg.empty();
            char name[24];
            snprintf(name, sizeof(name), "%s_%016llx", h.stage ? "ps" : "vs", (unsigned long long)h.hash);
            c.name = name;
        });
    }
    std::unique_ptr<RenderSampler> createSampler(const RenderSamplerDesc &desc) override {
        auto s = std::make_unique<GxmSampler>();
        s->desc = desc;
        return s;
    }
    std::unique_ptr<RenderPipeline> createComputePipeline(const RenderComputePipelineDesc &) override {
        auto p = std::make_unique<GxmPipeline>();
        p->usable = false;
        p->resolved = true;
        return p;
    }
    std::unique_ptr<RenderPipeline> createGraphicsPipeline(const RenderGraphicsPipelineDesc &d) override {
        auto p = std::make_unique<GxmPipeline>();
        p->vs = d.vertexShader ? static_cast<const GxmShader *>(d.vertexShader)->core : nullptr;
        p->ps = d.pixelShader ? static_cast<const GxmShader *>(d.pixelShader)->core : nullptr;
        p->hostPass = p->vs && p->vs->host && d.inputElementsCount == 0;
        for (uint32_t i = 0; i < d.inputSlotsCount; ++i) {
            const RenderInputSlot &s = d.inputSlots[i];
            if (s.index > 16) continue;
            p->slotStride[s.index] = s.stride;
            p->slotInstanced[s.index] = s.classification == RenderInputSlotClassification::PER_INSTANCE_DATA;
        }
        for (uint32_t i = 0; i < d.inputElementsCount; ++i) {
            const RenderInputElement &e = d.inputElements[i];
            if (e.slotIndex > 16) continue;
            p->elements.push_back({e.location, e.slotIndex, e.alignedByteOffset, e.format});
            if (e.format == RenderFormat::B8G8R8A8_UNORM && e.location < 32) p->bgraMask |= 1u << e.location;
        }
        if (p->vs && !p->vs->host) p->bgraMask &= p->vs->inputMask;
        else p->bgraMask = 0;
        p->blend = d.renderTargetBlend[0];
        p->colorFormat = d.renderTargetCount ? d.renderTargetFormat[0] : RenderFormat::UNKNOWN;
        p->depthFormat = d.depthTargetFormat;
        p->depthEnabled = d.depthEnabled;
        p->depthWrite = d.depthWriteEnabled;
        p->depthFunc = d.depthFunction;
        p->stencilEnabled = d.stencilEnabled;
        p->stencilReadMask = uint8_t(d.stencilReadMask);
        p->stencilWriteMask = uint8_t(d.stencilWriteMask);
        p->stencilFront = d.stencilFrontFace;
        p->cull = d.cullMode;
        p->front = d.frontFace;
        p->topology = d.primitiveTopology;
        if (d.renderTargetCount > 1) LogLimited("mrt", "a pipeline with %u render targets: the first one is drawn", d.renderTargetCount);
        return p;
    }
    std::unique_ptr<RenderPipeline> createRaytracingPipeline(const RenderRaytracingPipelineDesc &, const RenderPipeline *) override {
        return nullptr;
    }
    std::unique_ptr<RenderCommandQueue> createCommandQueue(RenderCommandListType) override {
        return std::make_unique<GxmCommandQueue>();
    }
    std::unique_ptr<RenderBuffer> createBuffer(const RenderBufferDesc &desc) override {
        return std::make_unique<GxmBuffer>(desc);
    }
    std::unique_ptr<RenderTexture> createTexture(const RenderTextureDesc &desc) override {
        return std::make_unique<GxmTexture>(desc);
    }
    std::unique_ptr<RenderAccelerationStructure> createAccelerationStructure(const RenderAccelerationStructureDesc &) override {
        return nullptr;
    }
    std::unique_ptr<RenderPool> createPool(const RenderPoolDesc &) override { return std::make_unique<GxmPool>(); }
    std::unique_ptr<RenderPipelineLayout> createPipelineLayout(const RenderPipelineLayoutDesc &) override {
        return std::make_unique<GxmPipelineLayout>();
    }
    std::unique_ptr<RenderCommandFence> createCommandFence() override { return std::make_unique<GxmCommandFence>(); }
    std::unique_ptr<RenderCommandSemaphore> createCommandSemaphore() override {
        return std::make_unique<GxmCommandSemaphore>();
    }
    std::unique_ptr<RenderFramebuffer> createFramebuffer(const RenderFramebufferDesc &desc) override {
        auto fb = std::make_unique<GxmFramebuffer>();
        if (desc.colorAttachmentsCount > 0 && desc.colorAttachments && desc.colorAttachments[0]) {
            fb->color = const_cast<GxmTexture *>(static_cast<const GxmTexture *>(desc.colorAttachments[0]));
            fb->width = fb->color->desc.width;
            fb->height = fb->color->desc.height;
        }
        if (desc.depthAttachment) {
            fb->depth = const_cast<GxmTexture *>(static_cast<const GxmTexture *>(desc.depthAttachment));
            if (!fb->color) {
                fb->width = fb->depth->desc.width;
                fb->height = fb->depth->desc.height;
            }
        }
        return fb;
    }
    std::unique_ptr<RenderQueryPool> createQueryPool(uint32_t count) override {
        return std::make_unique<GxmQueryPool>(count);
    }
    void setBottomLevelASBuildInfo(RenderBottomLevelASBuildInfo &, const RenderBottomLevelASMesh *, uint32_t, bool,
                                   bool) override {}
    void setTopLevelASBuildInfo(RenderTopLevelASBuildInfo &, const RenderTopLevelASInstance *, uint32_t, bool,
                                bool) override {}
    void setShaderBindingTableInfo(RenderShaderBindingTableInfo &, const RenderShaderBindingGroups &, const RenderPipeline *,
                                   RenderDescriptorSet **, uint32_t) override {}
    const RenderDeviceCapabilities &getCapabilities() const override { return capabilities; }
    const RenderDeviceDescription &getDescription() const override { return description; }
    RenderSampleCounts getSampleCountsSupported(RenderFormat) const override { return RenderSampleCount::COUNT_1; }
    bool beginCapture() override { return false; }
    bool endCapture() override { return false; }
};

struct GxmInterface : RenderInterface {
    RenderInterfaceCapabilities capabilities;
    std::vector<std::string> names{"PS Vita GXM"};
    std::unique_ptr<RenderDevice> createDevice(const std::string &) override { return std::make_unique<GxmDevice>(); }
    const std::vector<std::string> &getDeviceNames() const override { return names; }
    const RenderInterfaceCapabilities &getCapabilities() const override { return capabilities; }
};

}  // namespace

GxmStats &GetGxmStats() { return g_stats; }

void SetGxmLogCallback(void (*callback)(const char *message)) { g_log = callback; }

bool GxmSetBlendConstant(RenderCommandList *, const float *) { return true; }

bool GxmPipelineUsable(const RenderPipeline *pipeline) {
    auto *p = const_cast<GxmPipeline *>(static_cast<const GxmPipeline *>(pipeline));
    return p && p->resolve();
}

std::unique_ptr<RenderInterface> CreateGxmInterface() { return std::make_unique<GxmInterface>(); }

}  // namespace plume
