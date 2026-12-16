// shark_test (bejeweled3 Vita port, renderer milestone 2): does libshacccg (ur0:data/libshacccg.suprx, through
// vitaShaRK) compile the kind of Cg the game's shaders become? Compiles a vertex shader (a 4x4 matrix from a uniform
// buffer, colour and texcoord through) and a fragment shader (texture x colour, alpha test, discard), writes each
// GXP and a log to ux0:data/shark_test/, then exits. Runs on the console and in Vita3K.
#include <psp2/kernel/processmgr.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <vitashark.h>

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define DIR "ux0:data/shark_test"

unsigned int sceUserMainThreadStackSize = 4 * 1024 * 1024;
int _newlib_heap_size_user = 64 * 1024 * 1024;

static const char *kTrivialV = "float4 main(float4 p : POSITION) : POSITION { return p; }\n";
static const char *kTrivialF = "float4 main(uniform float4 c) : COLOR { return c; }\n";

static SceUID g_log = -1;
static void logf(const char *fmt, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, sizeof(buf) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) return;
    if (n > (int)sizeof(buf) - 2) n = sizeof(buf) - 2;
    buf[n++] = '\n';
    if (g_log >= 0) sceIoWrite(g_log, buf, n);
}

static void on_shark_log(const char *msg, shark_log_level level, int line) {
    logf("  shark %s line %d: %s", level == SHARK_LOG_ERROR ? "ERROR" : level == SHARK_LOG_WARNING ? "warning" : "info",
         line, msg);
}

static const char *kVertex =
    "struct Consts { float4 c[256]; };\n"
    "void main(float4 iPosition0 : ATTR0, float4 iColor0 : ATTR1, float4 iTexCoord0 : ATTR2,\n"
    "          uniform Consts vsc : BUFFER[0],\n"
    "          uniform float4 g_Screen,\n"
    "          out float4 oPos : POSITION, out float4 oColor0 : COLOR0, out float4 oTexCoord0 : TEXCOORD0)\n"
    "{\n"
    "    float4 r3 = iPosition0;\n"
    "    float4 r2 = r3.wwww * vsc.c[3].xwzy;\n"
    "    r2 = r3.zzzz * vsc.c[2].xwzy + r2;\n"
    "    r2 = r3.yyyy * vsc.c[1].xzyw + r2.xzwy;\n"
    "    oPos = r3.xxxx * vsc.c[0] + r2.xzyw;\n"
    "    if (g_Screen.z != 0.0) {\n"
    "        float2 pixel = oPos.xy * g_Screen.xy + g_Screen.zw * oPos.w;\n"
    "        oPos.xy = pixel * float2(2.0, -2.0) / float2(960.0, 544.0) + float2(-1.0, 1.0) * oPos.w;\n"
    "    }\n"
    "    oColor0 = iColor0;\n"
    "    oTexCoord0 = iTexCoord0;\n"
    "}\n";

static const char *kFragment =
    "float4 main(float4 iColor0 : COLOR0, float4 iTexCoord0 : TEXCOORD0,\n"
    "            uniform sampler2D t0 : TEXUNIT0, uniform float4 g_Alpha) : COLOR\n"
    "{\n"
    "    float4 r0 = tex2D(t0, iTexCoord0.xy);\n"
    "    float4 oC0 = r0 * iColor0;\n"
    "    float func = g_Alpha.x, ref = g_Alpha.y, a = oC0.w;\n"
    "    bool ok = func == 7.0 || (func == 1.0 && a < ref) || (func == 2.0 && a == ref) ||\n"
    "                (func == 3.0 && a <= ref) || (func == 4.0 && a > ref) || (func == 5.0 && a != ref) ||\n"
    "                (func == 6.0 && a >= ref);\n"
    "    if (!ok) discard;\n"
    "    return oC0;\n"
    "}\n";

static int compile_one(const char *name, const char *src, shark_type type) {
    uint32_t size = (uint32_t)strlen(src); // in: source length, out: GXP size
    SceGxmProgram *p = shark_compile_shader_extended(src, &size, type, SHARK_OPT_DEFAULT, SHARK_DISABLE,
                                                     SHARK_DISABLE, SHARK_DISABLE);
    if (!p) {
        logf("%s: FAILED", name);
        shark_clear_output();
        return 0;
    }
    char path[128];
    snprintf(path, sizeof(path), DIR "/%s.gxp", name);
    SceUID f = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (f >= 0) {
        sceIoWrite(f, p, size);
        sceIoClose(f);
    }
    logf("%s: ok, %u bytes -> %s", name, size, path);
    shark_clear_output();
    return 1;
}

// Every shader of the pack vita_cg.py writes (ux0:data/bejeweled3/vita_shaders.pack), when it is there.
static void compile_pack(void) {
    SceUID f = sceIoOpen("ux0:data/bejeweled3/vita_shaders.pack", SCE_O_RDONLY, 0);
    if (f < 0) {
        logf("no pack");
        return;
    }
    static uint8_t buf[1 << 20];
    int n = sceIoRead(f, buf, sizeof(buf));
    sceIoClose(f);
    uint32_t h[7];
    memcpy(h, buf, sizeof(h));
    if (n < 28 || memcmp(buf, "BJ3G", 4) != 0) {
        logf("bad pack");
        return;
    }
    uint32_t off = 28 + h[3] * 120 + h[4] * 8 + h[5] * 20;
    int ok = 0;
    for (uint32_t i = 0; i < h[6] && off + 28 <= (uint32_t)n; ++i) {
        uint32_t r[7];
        memcpy(r, buf + off, sizeof(r));
        const char *src = (const char *)buf + off + 28;
        char name[40];
        snprintf(name, sizeof(name), "%s_%08x%08x", r[2] ? "ps" : "vs", (unsigned)r[1], (unsigned)r[0]);
        ok += compile_one(name, src, r[2] ? SHARK_FRAGMENT_SHADER : SHARK_VERTEX_SHADER);
        off += 28 + r[6];
    }
    logf("pack: compiled %d of %u", ok, (unsigned)h[6]);
}

int main(void) {
    sceIoMkdir(DIR, 0777);
    g_log = sceIoOpen(DIR "/log.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    logf("shark_test start");
    shark_install_log_cb(on_shark_log);
    shark_set_warnings_level(SHARK_WARN_MEDIUM);
    const int init = shark_init_simple("ur0:data/libshacccg.suprx");
    logf("shark_init_simple: %d", init);
    if (init >= 0) {
        compile_one("trivial_v", kTrivialV, SHARK_VERTEX_SHADER);
        compile_one("trivial_f", kTrivialF, SHARK_FRAGMENT_SHADER);
        int ok = compile_one("vertex", kVertex, SHARK_VERTEX_SHADER);
        ok += compile_one("fragment", kFragment, SHARK_FRAGMENT_SHADER);
        logf("compiled %d of 2", ok);
        compile_pack();
        shark_end();
    }
    logf("shark_test end");
    if (g_log >= 0) sceIoClose(g_log);
    sceKernelExitProcess(0);
    return 0;
}
