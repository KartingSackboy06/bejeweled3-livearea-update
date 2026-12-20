// The first launch: plume compiles every shader before the game can draw (58, 14 s) and keeps them in ux0:data/bejeweled3/gxp. This shows how far
// it is (2026-12-19, the user), from the first shader that really has to be compiled to the last one; later launches never get here.
// Put into the app as src/bejeweled3_shader_screen.cpp by apply_vita_shader_screen.py. The pictures are the player's own (main.rsb).
#include <rex/platform.h>

#if REX_PLATFORM_VITA
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <atomic>
#include <memory>
#include <string>
#include <thread>

#include <rex/logging.h>

#include "bj3_shader_screen_art.h"

namespace {
std::atomic<int> g_done{0}, g_total{0};
std::atomic<int> g_end{0};  // 1 all there, 2 no compiler
std::atomic<bool> g_started{false}, g_shown_last{false};

// Tests only (introshot.txt): shot.req answered with what the display shows.
void Shot() {
  SceIoStat st;
  if (sceIoGetstat("ux0:data/bejeweled3/shot.req", &st) < 0) return;
  sceIoRemove("ux0:data/bejeweled3/shot.req");
  SceDisplayFrameBuf fb{};
  fb.size = sizeof(fb);
  if (sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME) < 0 || !fb.base || fb.pitch != 960) return;
  const SceUID fd = sceIoOpen("ux0:data/bejeweled3/shot.tmp", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
  if (fd < 0) return;
  sceIoWrite(fd, fb.base, 960 * 544 * 4);
  sceIoClose(fd);
  sceIoRemove("ux0:data/bejeweled3/shot.raw");
  sceIoRename("ux0:data/bejeweled3/shot.tmp", "ux0:data/bejeweled3/shot.raw");
}

void ScreenThread() {
  // Core 0 is idle until the game's main thread takes it; the compiler runs on the others (sharing one halved its speed).
  sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_0);
  const uint64_t t0 = sceKernelGetProcessTimeWide();
  constexpr uint32_t kBytes = (960 * 544 * 4 + 0x3FFFF) & ~0x3FFFFu;
  const SceUID uid = sceKernelAllocMemBlock("shader_screen", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, kBytes, nullptr);
  void *screen = nullptr;
  if (uid >= 0) sceKernelGetMemBlockBase(uid, &screen);
  auto art = std::make_unique<bj3art::ShaderScreen>();
  if (!screen || !art->Open("ux0:data/bejeweled3/game_root/main.rsb")) {
    REXLOG_INFO("[shaderscreen] not shown: screen {}, pictures missing in main.rsb or no memory", screen != nullptr);
    art.reset();
    if (uid >= 0) sceKernelFreeMemBlock(uid);
    g_shown_last.store(true);
    return;
  }
  const uint64_t opened = sceKernelGetProcessTimeWide();
  SceIoStat st;
  const bool shots = sceIoGetstat("ux0:data/bejeweled3/introshot.txt", &st) >= 0;
  float shown = -1;
  int text = -1, pictures = 0;
  uint64_t drawing = 0;
  for (;;) {
    const int end = g_end.load(std::memory_order_acquire), total = std::max(1, g_total.load()), done = end == 1 ? total : std::min(g_done.load(), total);
    const float want = float(done) / total;
    const float next = shown < 0 ? want : std::min(want, shown + std::max(0.01f, (want - shown) * 0.5f));
    if (next != shown || done != text || end == 2) {
      shown = next, text = done;
      const uint64_t a = sceKernelGetProcessTimeWide();
      if (end == 2) art->Draw(0, "The shader compiler is missing", "Install it with ShaRKBR33D, then start the game again");
      else art->Draw(shown, "Preparing shaders  " + std::to_string(done) + " of " + std::to_string(total), "This only happens the first time");
      for (const auto &b : art->changed)
        if (b.last > b.first) std::memcpy(static_cast<uint8_t *>(screen) + b.first * 960 * 4, art->frame.at(0, b.first), size_t(b.last - b.first) * 960 * 4);
      drawing += sceKernelGetProcessTimeWide() - a;
      if (!pictures++) {
        SceDisplayFrameBuf fb{};
        fb.size = sizeof(fb);
        fb.base = screen;
        fb.pitch = fb.width = 960;
        fb.height = 544;
        fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
        sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
        REXLOG_INFO("[shaderscreen] shown after {:.2f} s", (sceKernelGetProcessTimeWide() - t0) / 1e6);
      }
    }
    if (end == 2) { sceKernelDelayThread(8000000); break; }
    if (shots) Shot();
    if (end == 1 && shown >= 1) { sceKernelDelayThread(350000); break; }
    sceKernelDelayThread(60000);
  }
  g_shown_last.store(true, std::memory_order_release);
  REXLOG_INFO("[shaderscreen] {} of {} shaders, {} pictures of {:.0f} ms; artwork read in {:.2f} s, {:.1f} s in all", g_done.load(), g_total.load(), pictures,
              drawing / 1e3 / std::max(pictures, 1),
              (opened - t0) / 1e6, (sceKernelGetProcessTimeWide() - t0) / 1e6);
  art.reset();
  // It stays until the movie or the game shows a picture.
  for (;;) {
    sceKernelDelayThread(50000);
    SceDisplayFrameBuf fb{};
    fb.size = sizeof(fb);
    if (sceDisplayGetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME) >= 0 && fb.base != screen) break;
  }
  sceKernelDelayThread(100000);
  sceKernelFreeMemBlock(uid);
}
}  // namespace

// plume_gxm.cpp: a shader has to be compiled (the first call brings the screen up) or is done.
extern "C" void bj3_shader_screen(int done, int total) {
  g_total.store(total);
  g_done.store(done);
  if (!g_started.exchange(true)) std::thread(ScreenThread).detach();
}
// All of them are through; waits until the screen has said so.
extern "C" void bj3_shader_screen_end(int compiler_missing) {
  if (!g_started.load()) return;
  g_end.store(compiler_missing ? 2 : 1, std::memory_order_release);
  for (int i = 0; i < 1100 && !g_shown_last.load(std::memory_order_acquire); ++i) sceKernelDelayThread(10000);
}
#endif
