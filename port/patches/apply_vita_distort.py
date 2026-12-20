#!/usr/bin/env python3
"""The shock waves' screen distortion in the copy to the display (distort.cpp), not in ~3 extra full-screen passes a frame. After apply_vita_gpu_window and
apply_vita_shader_screen. Off: nodistortnative.txt. Idempotent. Usage: apply_vita_distort.py <bj3vita tree>"""
import pathlib, sys
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
here = pathlib.Path(__file__).resolve().parent
MARK = 'apply_vita_distort.py'
def edit(rel, pairs):
    p = root / rel; s = p.read_text()
    if MARK in s: return
    for a, b in pairs:
        assert s.count(a) == 1, (rel, a[:70], s.count(a)); s = s.replace(a, b)
    p.write_text(s); print('distort:', rel)
dst = root / 'app/src/bejeweled3_distort.cpp'
if not dst.exists() or dst.read_text() != (here / 'distort.cpp').read_text():
    dst.write_text((here / 'distort.cpp').read_text()); print('distort:', dst.name)
a = '    src/bejeweled3_frame_hooks.cpp\n'
edit('app/CMakeLists.txt', [(a, a + f'    src/bejeweled3_distort.cpp  # {MARK}\n')])
p = root / 'app/generated/default/bejeweled3_recomp.23.cpp'; s = p.read_text()
if MARK not in s:
    a = '\t{ static const bool skip = [] { FILE* f = std::fopen("ux0:data/bejeweled3/nodistort.txt"'
    assert s.count(a) == 1
    s = s.replace(a, f'\tif (Bj3DistortNative(ctx, base, r31.u32)) goto loc_829E0E30;  // {MARK}\n' + a)
    i = s.rindex('DEFINE_REX_FUNC(sub_829E0D90)')
    s = s[:i] + f'bool Bj3DistortNative(PPCContext& ctx, uint8_t* base, uint32_t manager);  // {MARK}\n' + s[i:]
    p.write_text(s); print('distort: recomp.23')
edit('app/thirdparty/plume/plume_gxm.cpp', [
    ('    {"present_plain_ps", 1,\n', f'''    // {MARK}: the scan-out bent by the shock waves' map (u_move: how far a full step of the map goes).
    {{"present_distort_ps", 1,
     "half4 main(float2 uv : TEXCOORD0, uniform sampler2D s0 : TEXUNIT0, uniform sampler2D s1 : TEXUNIT1,\\n"
     "           uniform half4 u_params, uniform float4 u_move) : COLOR\\n"
     "{{\\n"
     "    float2 at = uv + (tex2D(s1, uv).rg - 0.50196) * u_move.xy;\\n"
     "    half3 c = tex2D(s0, at).rgb;\\n"
     "    return half4(c * (u_params.x + c * (u_params.y + c * u_params.z)), 1.0);\\n"
     "}}\\n"}},
    {{"present_plain_ps", 1,
'''),
    ('ShaderCore *g_presentCurve = nullptr, *g_presentPlain = nullptr;', f'''ShaderCore *g_presentDistort = nullptr;  // {MARK}
const SceGxmProgramParameter *g_presentDistortParams = nullptr, *g_presentDistortMove = nullptr;
GpuAlloc g_distortMaps[4];  // 128x72, two bytes a texel; the GPU may still read the last ones
uint32_t g_distortTurn = 0, g_distortDraws = 0;
uint64_t g_distortUs = 0;
float g_distortScale = 0.0f;
ShaderCore *g_presentCurve = nullptr, *g_presentPlain = nullptr;'''),
    ('alt == 4 ? g_presentPlain : g_resolvePlain;', 'alt == 4 ? g_presentPlain : alt == 6 ? g_presentDistort : g_resolvePlain;'),
    ('            if (want) fp = p->fragmentProgram(vp->gxp, colorTarget, false, want);\n            if (fp) present = want;\n',
     f'''            if (want && g_presentDistort && bj3_distort_map) {{  // {MARK}
                const uint64_t t0 = sceKernelGetProcessTimeWide();
                GpuAlloc &map = g_distortMaps[(g_distortTurn + 1) % 4];
                if (!map.ptr) map = GpuAllocate(128 * 2 * 72, 256, false);
                g_distortScale = map.ptr ? bj3_distort_map(map.ptr, 256) : 0.0f;
                if (g_distortScale > 0.0f) fp = p->fragmentProgram(vp->gxp, colorTarget, false, 6);
                if (fp) {{
                    present = 6, ++g_distortTurn;
                    g_distortUs += sceKernelGetProcessTimeWide() - t0;
                    if (++g_distortDraws % 100 == 0) Log("[distort] %u pictures, the map %.2f ms each", g_distortDraws, g_distortUs / 1000.0 / g_distortDraws);
                }}
            }}
            if (want && !fp) fp = p->fragmentProgram(vp->gxp, colorTarget, false, want);
            if (fp && !present) present = want;
'''),
    ('            if (present == 3) {\n', f'''            if (present == 6) {{  // {MARK}
                void *buf = nullptr;
                sceGxmReserveFragmentDefaultUniformBuffer(g.ctx, &buf);
                const bool plain = u.param0 == 1.0f;
                const float a = plain ? 1.0f : -4.0f - u.param0, b = plain ? 0.0f : u.param1;
                const float params[4] = {{a, b, 1.0f - a - b, 0.0f}}, move[4] = {{0.1f * g_distortScale, 0.15f * g_distortScale, 0.0f, 0.0f}};
                SetUniform(buf, g_presentDistortParams, params);
                SetUniform(buf, g_presentDistortMove, move);
                SceGxmTexture tex;
                if (sceGxmTextureInitLinear(&tex, g_distortMaps[g_distortTurn % 4].ptr, SCE_GXM_TEXTURE_FORMAT_U8U8_00GR, 128, 72, 0) >= 0) {{
                    sceGxmTextureSetMinFilter(&tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
                    sceGxmTextureSetMagFilter(&tex, SCE_GXM_TEXTURE_FILTER_LINEAR);
                    sceGxmTextureSetUAddrMode(&tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
                    sceGxmTextureSetVAddrMode(&tex, SCE_GXM_TEXTURE_ADDR_CLAMP);
                    sceGxmSetFragmentTexture(g.ctx, 1, &tex);
                }}
            }} else if (present == 3) {{
'''),
    ('        g_presentPlain = usable("present_plain_ps", "present_plain_ps_b");\n', '''        g_presentPlain = usable("present_plain_ps", "present_plain_ps_b");
        g_presentDistort = usable("present_distort_ps", "present_distort_ps");
        if (g_presentDistort) {
            g_presentDistortParams = sceGxmProgramFindParameterByName(g_presentDistort->get(0)->program, "u_params");
            g_presentDistortMove = sceGxmProgramFindParameterByName(g_presentDistort->get(0)->program, "u_move");
            if (!g_presentDistortParams || !g_presentDistortMove) g_presentDistort = nullptr;
        }
        Log("distortion in the copy to the display: %s", g_presentDistort ? "yes" : "not usable");
'''),
    ('extern "C" void bj3_shader_screen(int done, int total) __attribute__((weak));', 'extern "C" float bj3_distort_map(uint8_t *out, int stride) __attribute__((weak));  // ' + MARK + '\nextern "C" void bj3_shader_screen(int done, int total) __attribute__((weak));'),
])
