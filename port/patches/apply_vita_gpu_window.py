#!/usr/bin/env python3
"""Test aid: the GPU time by pass in the first 2 s after a gem was set off, and switches to find out what it goes to (2026-12-19).

With gputime.txt + powergems.txt: "[gpuwin] kind f round 0: ..." in perf.log, one line per test. nodistort.txt: the screen distortion pass (829DD618) is not drawn.
fxhide.txt ("14 17"): board effects of these kinds are not drawn. Without the files nothing changes. Idempotent.
"""
import pathlib, sys
root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')
MARK = 'apply_vita_gpu_window.py'
def edit(rel, pairs):
    p = root / rel; s = p.read_text()
    if MARK in s: print('already', rel); return
    for a, b in pairs:
        assert s.count(a) == 1, (rel, a[:70], s.count(a)); s = s.replace(a, b)
    p.write_text(s); print('patched', rel)
edit('app/thirdparty/plume/plume_gxm.cpp', [
    ('constexpr uint32_t kSceneRing = 2048;', 'constexpr uint32_t kSceneRing = 4096;'),
    ('void EndScene() {\n    if (!g.inScene) return;\n', '''}  // namespace
// %s
extern "C" unsigned long long bj3_gpu_window_now(void) { return sceKernelGetProcessTimeWide(); }
extern "C" void bj3_gpu_window(unsigned long long fromUs, unsigned lengthUs, int frames, const char *label) {
    if (!g_exp || frames <= 0) return;
    const uint32_t head = g_sceneTimesHead.load(std::memory_order_acquire);
    struct Kind { uint32_t w, h, scenes, draws; bool depth, display; uint64_t us; } kinds[12] = {};
    int count = 0;
    uint64_t prevDone = 0, busy = 0;
    for (uint32_t i = head > kSceneRing ? head - kSceneRing : 0; i != head; ++i) {
        const SceneTime t = g_sceneTimes[i %% kSceneRing];
        if (!t.doneUs) break;
        const uint64_t start = std::max(t.submitUs, prevDone), us = t.doneUs > start ? t.doneUs - start : 0;
        prevDone = t.doneUs;
        if (t.submitUs < fromUs || t.submitUs >= fromUs + lengthUs) continue;
        if (!t.swapchain) busy += us;
        int k = 0;
        while (k < count && !(kinds[k].w == t.w && kinds[k].h == t.h && kinds[k].depth == t.depth && kinds[k].display == t.swapchain)) ++k;
        if (k == count) { if (count == 12) continue; kinds[count++] = {t.w, t.h, 0, 0, t.depth, t.swapchain, 0}; }
        kinds[k].scenes++, kinds[k].draws += t.draws, kinds[k].us += us;
    }
    char line[700];
    int used = 0;
    for (int k = 0; k < count && used < int(sizeof(line)) - 90; ++k)
        used += snprintf(line + used, sizeof(line) - used, "; %%ux%%u%%s%%s x%%.1f %%.1f draws %%.1f ms", kinds[k].w, kinds[k].h, kinds[k].depth ? "+depth" : "",
                         kinds[k].display ? " display" : "", kinds[k].scenes / double(frames), kinds[k].draws / double(frames), kinds[k].us / 1000.0 / frames);
    Log("[gpuwin] %%s: %%d frames, GPU drawing %%.1f ms a frame%%s", label, frames, busy / 1000.0 / frames, used ? line : "");
}
namespace {
void EndScene() {
    if (!g.inScene) return;
''' % MARK)])
edit('app/generated/default/bejeweled3_recomp.23.cpp', [
    ('\tctx.lr = 0x829E0E1C;\n\t__imp__sub_829DD618(ctx, base);\n', '''\tctx.lr = 0x829E0E1C;
\t{ static const bool skip = [] { FILE* f = std::fopen("ux0:data/bejeweled3/nodistort.txt", "rb"); if (f) std::fclose(f); return f != nullptr; }();
\t  if (!skip) __imp__sub_829DD618(ctx, base); }  // %s
''' % MARK)])
edit('app/generated/hot/n_829DF7D8.h', [
    ('\tcr6.compare<int32_t>(l_r11.s32, 3, xer);\n\tif (cr6.lt) goto loc_829DF9D4;\n', '''\t{ static const uint32_t hide = [] { uint32_t m = 0; if (FILE* f = std::fopen("ux0:data/bejeweled3/fxhide.txt", "rb")) { int k; while (std::fscanf(f, "%%d", &k) == 1) m |= 1u << (k & 31); std::fclose(f); } return m; }();
\t  if ((hide >> (l_r11.u32 & 31)) & 1) goto loc_829E0D64; }  // %s
\tcr6.compare<int32_t>(l_r11.s32, 3, xer);\n\tif (cr6.lt) goto loc_829DF9D4;\n''' % MARK)])
