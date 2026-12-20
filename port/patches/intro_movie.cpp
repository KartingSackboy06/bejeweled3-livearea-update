// The PopCap intro movie on the Vita's hardware H.264 decoder, shown while the game loads (2026-12-19). Put into the app as
// src/bejeweled3_intro_movie.cpp by port/patches/apply_vita_intro_movie.py.
//
// The movie is intro_vita.mp4 next to main.rsb (port/tools/intro_vita.py: the player's own intro.wmv as 960x544 H.264 and AAC). It
// starts as soon as the display can be used, about ten seconds before the game's first picture, on a thread of its own, and covers the
// screen until it is over or Start is pressed: plume's display callback asks bj3_intro_picture() first. Its last picture stays until the
// game has one of its own.
// The game's own player (made by sub_82316FF8 in sub_82A504C0, the game's main) is refused: it already fails without XAudio (the native
// sound engine), and the game then goes straight on to loading. Without the file, or with nointro.txt, there is no movie.
// bejeweled3_intro_skip false: the game's own player, as before. Tests: introshot.txt answers shot.req during the movie.
#include <rex/system/xmemory.h>
#include <atomic>
#include <cstdint>

#include <rex/cvar.h>
#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/platform.h>

#if REX_PLATFORM_VITA
#include <arm_neon.h>
#include <malloc.h>
#include <psp2/audioout.h>
#include <psp2/avplayer.h>
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/dmac.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/shellutil.h>
#include <psp2/sysmodule.h>
#include <algorithm>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#include "bj3_game_art.h"  // apply_vita_shader_screen.py
#include "../generated/default/bejeweled3_pch.h"  // REX_CALL_INDIRECT_FUNC
#endif

REXCVAR_DECLARE(bool, bejeweled3_intro_skip);

#if REX_PLATFORM_VITA
extern "C" std::atomic<uint64_t> bj3_bytes_read;  // xboxkrnl_io.cpp: what the game has read from its files
#endif

namespace {
std::atomic<bool> g_on{false};    // the movie has the screen
std::atomic<bool> g_over{false};  // played to its end, or skipped: the game's next picture takes the screen
std::atomic<bool> g_game_shown{false};
std::atomic<uint8_t *> g_guest{nullptr};  // the game's memory, from its first call here

#if REX_PLATFORM_VITA
constexpr const char *kFile = "ux0:data/bejeweled3/game_root/intro_vita.mp4";
constexpr const char *kOff = "ux0:data/bejeweled3/nointro.txt";
constexpr uint32_t kW = 960, kH = 544, kScreen = (kW * kH * 4 + 0x3FFFF) & ~0x3FFFFu;

std::atomic<uint8_t *> g_picture{nullptr};
std::atomic<bool> g_stop_audio{false};
std::atomic<int> g_audio_blocks{0};

uint64_t Now() { return sceKernelGetProcessTimeWide(); }

void *Alloc(void *, uint32_t align, uint32_t size) { return memalign(std::max<uint32_t>(align, 16), size); }
void Free(void *, void *p) { free(p); }

// The decoder's pictures: physically contiguous, so CDRAM, or the PHYCONT pool once that is full.
void *AllocFrame(void *, uint32_t align, uint32_t size) {
  SceKernelAllocMemBlockOpt opt{};
  opt.size = sizeof(opt);
  opt.attr = SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_ALIGNMENT;
  opt.alignment = std::max<uint32_t>(align, 0x40000);
  SceUID uid = sceKernelAllocMemBlock("intro_frame", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, (size + 0x3FFFF) & ~0x3FFFFu, &opt);
  const SceUID cdram = uid;
  if (uid < 0)  // 1 MB steps, aligned to 1 MB by itself
    uid = sceKernelAllocMemBlock("intro_frame", SCE_KERNEL_MEMBLOCK_TYPE_USER_MAIN_PHYCONT_NC_RW, (size + 0xFFFFF) & ~0xFFFFFu, nullptr);
  void *p = nullptr;
  if (uid < 0 || sceKernelGetMemBlockBase(uid, &p) < 0) {
    REXLOG_INFO("[intro] no memory for the pictures: {} bytes, alignment {}: CDRAM {:08X}, PHYCONT {:08X}", size, align, uint32_t(cdram), uint32_t(uid));
    return nullptr;
  }
  REXLOG_INFO("[intro] {} KB for the pictures from {}", size >> 10, cdram >= 0 ? "CDRAM" : "PHYCONT");
  return p;
}
void FreeBlock(void *p) {
  if (!p) return;
  const SceUID uid = sceKernelFindMemBlockByAddr(p, 0);
  if (uid >= 0) sceKernelFreeMemBlock(uid);
}
void FreeFrame(void *, void *p) { FreeBlock(p); }

// The file, whole in memory: read piece by piece by the player, it held up every other read from the card (58 small shader files took
// 2.1 s instead of 0.2, 2026-12-19).
struct MemFile { uint8_t *p = nullptr; uint32_t size = 0; } g_file;
bool ReadFile() {
  const SceUID fd = sceIoOpen(kFile, SCE_O_RDONLY, 0);
  if (fd < 0) return false;
  const SceOff n = sceIoLseek(fd, 0, SCE_SEEK_END);
  sceIoLseek(fd, 0, SCE_SEEK_SET);
  if (n > 0 && n < (8 << 20) && (g_file.p = static_cast<uint8_t *>(malloc(size_t(n))))) {
    g_file.size = uint32_t(n);
    if (sceIoRead(fd, g_file.p, g_file.size) != int(n)) free(g_file.p), g_file = {};
  }
  sceIoClose(fd);
  return g_file.p != nullptr;
}
int MemOpen(void *, const char *) { return 0; }
int MemClose(void *) { return 0; }
int MemRead(void *, uint8_t *to, uint64_t at, uint32_t n) {
  if (at >= g_file.size) return 0;
  n = std::min<uint32_t>(n, g_file.size - uint32_t(at));
  std::memcpy(to, g_file.p + at, n);
  return int(n);
}
uint64_t MemSize(void *) { return g_file.size; }

void Show(uint8_t *p) {
  SceDisplayFrameBuf fb{};
  fb.size = sizeof(fb);
  fb.base = p;
  fb.pitch = kW;
  fb.pixelformat = SCE_DISPLAY_PIXELFORMAT_A8B8G8R8;
  fb.width = kW;
  fb.height = kH;
  sceDisplaySetFrameBuf(&fb, SCE_DISPLAY_SETBUF_NEXTFRAME);
  g_picture.store(p, std::memory_order_release);
  sceDisplayWaitSetFrameBuf();  // from here on the other picture is free
}

// NV12 (BT.709, video range) to the display's RGBA, two rows at a time.
void Convert(const uint8_t *src, uint32_t sw, uint32_t sh, uint8_t *dst) {
  const uint32_t w = std::min(sw, kW) & ~15u, h = std::min(sh, kH) & ~1u, stride = (sw + 15) & ~15u;
  const uint8_t *uv = src + size_t(stride) * ((sh + 15) & ~15u);
  const int16x8_t black = vdupq_n_s16(1192);
  const uint8x8_t ky = vdup_n_u8(149);
  for (uint32_t y = 0; y < h; y += 2) {
    const uint8_t *c = uv + size_t(y / 2) * stride;
    for (uint32_t x = 0; x < w; x += 16) {
      const uint8x8x2_t cc = vld2_u8(c + x);
      __builtin_prefetch(c + x + 128);
      const int16x8_t u = vreinterpretq_s16_u16(vsubl_u8(cc.val[0], vdup_n_u8(128)));
      const int16x8_t v = vreinterpretq_s16_u16(vsubl_u8(cc.val[1], vdup_n_u8(128)));
      const int16x8_t r = vmulq_n_s16(v, 115), b = vmulq_n_s16(u, 135);
      const int16x8_t g = vmlaq_n_s16(vmulq_n_s16(u, -14), v, -34);
      const int16x8x2_t rr = vzipq_s16(r, r), gg = vzipq_s16(g, g), bb = vzipq_s16(b, b);
      for (uint32_t row = 0; row < 2; ++row) {
        const uint8_t *sy = src + size_t(y + row) * stride + x;
        __builtin_prefetch(sy + 128);
        const uint8x16_t l = vld1q_u8(sy);
        uint8_t *out = dst + (size_t(y + row) * kW + x) * 4;
        for (int half = 0; half < 2; ++half) {
          const uint16x8_t m = vmull_u8(half ? vget_high_u8(l) : vget_low_u8(l), ky);
          const int16x8_t yy = vsubq_s16(vreinterpretq_s16_u16(vshrq_n_u16(m, 1)), black);
          uint8x8x4_t px;
          px.val[0] = vqrshrun_n_s16(vqaddq_s16(yy, rr.val[half]), 6);
          px.val[1] = vqrshrun_n_s16(vqaddq_s16(yy, gg.val[half]), 6);
          px.val[2] = vqrshrun_n_s16(vqaddq_s16(yy, bb.val[half]), 6);
          px.val[3] = vdup_n_u8(255);
          vst4_u8(out + half * 32, px);
        }
      }
    }
  }
}

void AudioThread(SceAvPlayerHandle player) {
  sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
  sceKernelChangeThreadPriority(0, 65);
  alignas(64) static int16_t block[2][2048 * 2];
  int port = -1, k = 0;
  uint32_t grain = 0;
  while (!g_stop_audio.load(std::memory_order_acquire)) {
    SceAvPlayerFrameInfo a{};
    if (!sceAvPlayerIsActive(player) || !sceAvPlayerGetAudioData(player, &a) || !a.pData) {
      sceKernelDelayThread(2000);
      continue;
    }
    const uint32_t ch = a.details.audio.channelCount, n = ch ? a.details.audio.size / (2 * ch) : 0;
    if ((ch != 1 && ch != 2) || !n || n > 2048) continue;
    if (port < 0) {
      port = sceAudioOutOpenPort(SCE_AUDIO_OUT_PORT_TYPE_MAIN, n, a.details.audio.sampleRate,
                                 ch == 2 ? SCE_AUDIO_OUT_MODE_STEREO : SCE_AUDIO_OUT_MODE_MONO);
      grain = n;
      if (port < 0) {
        REXLOG_INFO("[intro] no audio port: {:08X} ({} samples, {} Hz, {} channels)", uint32_t(port), n, a.details.audio.sampleRate, ch);
        break;
      }
    }
    if (n != grain) continue;
    std::memcpy(block[k], a.pData, size_t(n) * ch * 2);
    sceAudioOutOutput(port, block[k]);
    k ^= 1;
    g_audio_blocks.fetch_add(1, std::memory_order_relaxed);
  }
  if (port >= 0) {
    if (g_audio_blocks.load()) sceAudioOutOutput(port, nullptr);  // the last block out
    sceAudioOutReleasePort(port);
  }
}

// Tests only (introshot.txt): plume takes screenshots from the game's first picture on, this from the movie's.
void ShotThread() {
  while (g_on.load(std::memory_order_acquire)) {
    sceKernelDelayThread(50000);
    SceIoStat st;
    const uint8_t *p = g_picture.load(std::memory_order_acquire);
    if (!p || sceIoGetstat("ux0:data/bejeweled3/shot.req", &st) < 0) continue;
    sceIoRemove("ux0:data/bejeweled3/shot.req");
    const SceUID fd = sceIoOpen("ux0:data/bejeweled3/shot.tmp", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd < 0) continue;
    static uint8_t *snap = static_cast<uint8_t *>(memalign(64, kW * kH * 4));
    if (snap) sceDmacMemcpy(snap, p, kW * kH * 4);
    sceIoWrite(fd, snap ? snap : p, kW * kH * 4);
    sceIoClose(fd);
    sceIoRemove("ux0:data/bejeweled3/shot.raw");
    sceIoRename("ux0:data/bejeweled3/shot.tmp", "ux0:data/bejeweled3/shot.raw");
  }
}

// The game's own count of its loading (GetLoadingThreadProgress, sub_8254E960): the app object's tasks and flags.
struct Load { uint32_t app = 0, tasks = 0, done = 0; bool started = false, loaded = false; };
Load ReadLoad() {
  Load l;
  uint8_t *base = g_guest.load(std::memory_order_acquire);
  if (!base) return l;
  auto u32 = [&](uint32_t va) { uint32_t v; std::memcpy(&v, ::rex::memory::GuestPtr(base, va), 4); return __builtin_bswap32(v); };
  l.app = u32(0x82B4F8B4);
  if (l.app < 0x40000000 || l.app >= 0x60000000) { l.app = 0; return l; }
  l.tasks = u32(l.app + 1556);
  l.done = u32(l.app + 1560);
  l.started = *::rex::memory::GuestPtr(base, l.app + 1477) != 0;
  l.loaded = *::rex::memory::GuestPtr(base, l.app + 1479) != 0;
  return l;
}
void LoadLogThread() {  // loadlog.txt
  const uint64_t t0 = Now();
  for (int after = 0; after < 10;) {
    const Load l = ReadLoad();
    REXLOG_INFO("[load] {:.2f} s: app {:08X}, tasks {} of {}, started {}, loaded {}, {} KB read", (Now() - t0) / 1e6, l.app, l.done, l.tasks,
                l.started, l.loaded, bj3_bytes_read.load() >> 10);
    if (l.loaded) ++after;
    sceKernelDelayThread(250000);
  }
}

// The PS button while the game loads froze the whole console (2026-12-18: no dump, no network; never in the menus or in play). Why is not proven: the loader
// takes memory through kubridge and the GPU's heaps all the time then, and the system stops the threads in the middle of it. So the button and the quick menu are
// locked, as games do while they must not be left (the system shows its sign), from the start until everything is loaded. Never longer than four minutes.
void ShellLockThread() {
  const uint64_t t0 = Now();
  const int init = sceShellUtilInitEvents(0);
  const int ps = sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN), quick = sceShellUtilLock(SCE_SHELL_UTIL_LOCK_TYPE_QUICK_MENU);
  REXLOG_INFO("[load] PS button locked: {:08X} {:08X} {:08X}", uint32_t(init), uint32_t(ps), uint32_t(quick));
  bool loaded = false;
  while (!loaded && Now() - t0 < 240'000'000) {
    sceKernelDelayThread(200000);
    loaded = ReadLoad().loaded;
  }
  sceKernelDelayThread(1000000);  // the last blocks
  sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_PS_BTN);
  sceShellUtilUnlock(SCE_SHELL_UTIL_LOCK_TYPE_QUICK_MENU);
  REXLOG_INFO("[load] {} after {:.1f} s: PS button free", loaded ? "loaded" : "not loaded", (Now() - t0) / 1e6);
}

void MovieThread() {
  sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
  sceKernelChangeThreadPriority(0, 90);
  const uint64_t t0 = Now();
  uint8_t *screen[2] = {}, *copy = nullptr;
  for (auto &s : screen) {
    const SceUID uid = sceKernelAllocMemBlock("intro_screen", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, kScreen, nullptr);
    void *p = nullptr;
    if (uid >= 0) sceKernelGetMemBlockBase(uid, &p);
    s = static_cast<uint8_t *>(p);
  }
  // The decoder's pictures are uncached: the DMA engine brings each into cached memory for the conversion.
  constexpr uint32_t kCopy = (kW * kH * 3 / 2 + 0xFFF) & ~0xFFFu;
  {
    const SceUID uid = sceKernelAllocMemBlock("intro_copy", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, kCopy, nullptr);
    void *p = nullptr;
    if (uid >= 0) sceKernelGetMemBlockBase(uid, &p);
    copy = static_cast<uint8_t *>(p);
  }
  const int mod = sceSysmoduleLoadModule(SCE_SYSMODULE_AVPLAYER);
  SceAvPlayerHandle player{};
  int rc = -1;
  bool opened = false;
  if (screen[0] && screen[1] && copy && mod >= 0) {
    for (auto *s : screen) std::memset(s, 0, kScreen);
    SceAvPlayerInitData init{};
    init.memoryReplacement.allocate = Alloc;
    init.memoryReplacement.deallocate = Free;
    init.memoryReplacement.allocateTexture = AllocFrame;
    init.memoryReplacement.deallocateTexture = FreeFrame;
    if (ReadFile()) {
      init.fileReplacement.open = MemOpen;
      init.fileReplacement.close = MemClose;
      init.fileReplacement.readOffset = MemRead;
      init.fileReplacement.size = MemSize;
    }
    init.basePriority = 0xA0;
    init.numOutputVideoFrameBuffers = 2;
    init.autoStart = SCE_TRUE;
    init.defaultLanguage = "eng";
    player = sceAvPlayerInit(&init);
    opened = int(player) != 0 && (uint32_t(player) >> 16) != 0x806A;
    if (opened) rc = sceAvPlayerAddSource(player, kFile);
  }
  int shown = 0, why = 0;  // why: 0 the end, 1 Start, 2 nothing came
  uint64_t first = 0, work = 0, worst = 0, dma_us = 0;
  bool dma = true;
  if (rc >= 0) {
    std::thread audio(AudioThread, player);
    bool held = true;  // Start counts once it has been seen up
    uint32_t buttons = 0;
    uint64_t last = Now();
    for (int k = 0;;) {
      // Both calls: which of them sees a press depends on where it comes from (the console's buttons, a pad, the test tools).
      SceCtrlData pad{}, pad2{};
      const int got = sceCtrlPeekBufferPositive(0, &pad, 1), got2 = sceCtrlPeekBufferPositive2(0, &pad2, 1);
      if (const uint32_t b = (got > 0 ? pad.buttons : 0) | (got2 > 0 ? pad2.buttons : 0); b != buttons) {
        REXLOG_INFO("[intro] buttons {:08X} / {:08X} (calls {:X}, {:X})", pad.buttons, pad2.buttons, uint32_t(got), uint32_t(got2));
        buttons = b;
      }
      if (got > 0 || got2 > 0) {
        const bool down = buttons & SCE_CTRL_START;
        if (down && !held) { why = 1; break; }
        held = down;
      }
      SceAvPlayerFrameInfo f{};
      if (sceAvPlayerGetVideoData(player, &f) && f.pData) {
        const uint64_t a = Now();
        const uint32_t w = f.details.video.width, h = f.details.video.height;
        const uint32_t bytes = ((w + 15) & ~15u) * ((h + 15) & ~15u) * 3 / 2;
        if (bytes > kCopy || !bytes) { why = 2; break; }
        if (dma && sceDmacMemcpy(copy, f.pData, bytes) < 0) dma = false;
        if (dma && shown < 3)  // the DMA engine and the cache agree
          for (uint32_t i = 0; i < 256 && dma; ++i) dma = copy[i * (bytes / 256)] == f.pData[i * (bytes / 256)];
        if (!dma) std::memcpy(copy, f.pData, bytes);
        dma_us += Now() - a;
        Convert(copy, w, h, screen[k]);
        const uint64_t spent = Now() - a;
        work += spent;
        worst = std::max(worst, spent);
        Show(screen[k]);
        k ^= 1;
        if (!shown++) {
          first = Now();
          REXLOG_INFO("[intro] first picture after {:.2f} s: {}x{}", (first - t0) / 1e6, w, h);
        }
        last = Now();
        continue;
      }
      const uint64_t quiet = Now() - last;
      if (shown && !sceAvPlayerIsActive(player)) break;
      if (quiet > (shown ? 3'000'000u : 6'000'000u)) { why = 2; break; }
      sceKernelDelayThread(3000);
    }
    if (why == 1) {  // cut at once
      std::memset(screen[0], 0, kScreen);
      if (g_picture.load() != screen[0]) Show(screen[0]);
    }
    g_stop_audio.store(true, std::memory_order_release);
    audio.join();
    sceAvPlayerStop(player);
  }
  if (opened) sceAvPlayerClose(player);
  if (mod >= 0) sceSysmoduleUnloadModule(SCE_SYSMODULE_AVPLAYER);
  FreeBlock(copy);
  free(g_file.p);
  g_file = {};
  REXLOG_INFO("[intro] {}: {} pictures, {} sound blocks in {:.2f} s; a picture {:.1f} ms ({:.1f} of it the copy, longest {:.1f}, {}); module {:08X}, player {:08X}, "
              "source {:08X}",
              rc < 0 ? "not played" : why == 0 ? "played to the end" : why == 1 ? "skipped with Start" : "stopped, no picture came",
              shown, g_audio_blocks.load(), first ? (Now() - first) / 1e6 : 0.0, shown ? work / 1e3 / shown : 0.0, shown ? dma_us / 1e3 / shown : 0.0, worst / 1e3,
              dma ? "DMA copy" : "CPU copy", uint32_t(mod), uint32_t(player), uint32_t(rc));
  if (!shown) g_on.store(false, std::memory_order_release);
  g_over.store(true, std::memory_order_release);
  // The last picture stays until the game has shown one of its own.
  const uint64_t over = Now();
  if (shown) {
    while (!g_game_shown.load(std::memory_order_acquire)) sceKernelDelayThread(20000);
    REXLOG_INFO("[intro] the game's picture {:.2f} s after the movie", (Now() - over) / 1e6);
  }
  g_on.store(false, std::memory_order_release);
  g_picture.store(nullptr, std::memory_order_release);
  sceKernelDelayThread(100000);  // ShotThread off the picture
  for (auto *s : screen) FreeBlock(s);
}
#endif
}  // namespace

#if REX_PLATFORM_VITA
// plume_gxm.cpp, once GXM and its heaps are up.
extern "C" void bj3_intro_start() {
  static std::atomic<bool> once{false};
  if (once.exchange(true)) return;
  std::thread(ShellLockThread).detach();
  if (!REXCVAR_GET(bejeweled3_intro_skip)) return;
  SceIoStat st;
  if (sceIoGetstat("ux0:data/bejeweled3/loadlog.txt", &st) >= 0) std::thread(LoadLogThread).detach();
  if (sceIoGetstat(kOff, &st) >= 0 || sceIoGetstat(kFile, &st) < 0) {
    REXLOG_INFO("[intro] no movie (intro_vita.mp4 is not there, or nointro.txt is)");
    return;
  }
  g_on.store(true, std::memory_order_release);
  std::thread(MovieThread).detach();
  if (sceIoGetstat("ux0:data/bejeweled3/introshot.txt", &st) >= 0) std::thread(ShotThread).detach();
}

// The display callback: the movie's picture while it has the screen, null when the game's own is to be shown.
extern "C" const void *bj3_intro_picture() {
  if (!g_on.load(std::memory_order_acquire) || g_over.load(std::memory_order_acquire)) return nullptr;
  static uint8_t none;  // before the first picture: nothing of the game's either
  const uint8_t *p = g_picture.load(std::memory_order_acquire);
  return p ? p : &none;
}
// The game's picture is on the screen.
extern "C" void bj3_intro_game_shown() {
  g_game_shown.store(true, std::memory_order_release);
}
#endif

#if REX_PLATFORM_VITA
// The game compiles each of its 15 effects (EFFECTS\\*.FX in main.rsb) when it first needs it: 0.07-1 s, in the middle of play, and
// apply_vita_effect_native.py keeps the result. All of them once, on the first launch, on the game's own thread under the movie: the two calls of
// sub_82582D20 that turn a source into a compiled effect; nothing is created from it here. cache/fx_all says that it is done.
extern uint32_t Bj3FxcFind(const uint8_t *source, uint32_t size, uint64_t *key);
extern void Bj3FxcTake(uint8_t *to);
extern void Bj3FxcSave(uint64_t key, const uint8_t *data, uint32_t size);
REX_EXTERN(sub_82316958);         // allocate
REX_EXTERN(sub_825DD3B8);         // free
REX_EXTERN(__imp__sub_8255B070);  // the lock the game compiles under
REX_EXTERN(__imp__sub_8255B0D0);
REX_EXTERN(__imp__sub_825FC750);  // source -> compiler object

void CompileEffects(PPCContext &ctx, uint8_t *base) {
  constexpr const char *kDone = "ux0:data/bejeweled3/cache/fx_all";
  SceIoStat st;
  if (sceIoGetstat(kDone, &st) >= 0 || sceIoGetstat("ux0:data/bejeweled3/nofxc.txt", &st) >= 0) return;
  const uint64_t t0 = Now();
  std::vector<std::string> names;
  for (const char *n : {"BOARD_3D", "FRAME_INTERP", "GEM_3D", "GEM_LIGHT", "GEM_SUN", "GOLDIFY", "GRAYSCALE", "GRAYSCALE_COLORIZE", "MASK", "REWIND",
                        "SCREEN_DISTORT", "TUBECAP_3D", "TUBE_3D", "UNDER_DIALOG", "WAVE"})
    names.push_back(std::string("EFFECTS\\") + n + ".FX");
  std::vector<bj3art::Pic> none;
  std::vector<std::vector<uint8_t>> source;
  bj3art::Bundle("ux0:data/bejeweled3/game_root/main.rsb").Load("Init_Common", names, none, source);

  auto ld = [&](uint32_t va) { uint32_t v; std::memcpy(&v, ::rex::memory::GuestPtr(base, va), 4); return __builtin_bswap32(v); };
  auto st32 = [&](uint32_t va, uint32_t v) { v = __builtin_bswap32(v); std::memcpy(::rex::memory::GuestPtr(base, va), &v, 4); };
  const PPCContext saved = ctx;
  const uint32_t frame = (saved.r1.u32 - 512) & ~15u, object = frame + 96, buffer = frame + 100, error = frame + 104, lock = 0x820763E8;
  st32(frame, saved.r1.u32);
  auto call = [&](auto fn, uint32_t a = 0, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0, uint32_t e = 0, uint32_t f = 0, uint32_t g = 0) {
    ctx.r1.u64 = frame;
    ctx.r3.u64 = a, ctx.r4.u64 = b, ctx.r5.u64 = c, ctx.r6.u64 = d, ctx.r7.u64 = e, ctx.r8.u64 = f, ctx.r9.u64 = g;
    fn(ctx, base);
    return ctx.r3.u32;
  };
  auto method = [&](uint32_t obj, uint32_t slot, uint32_t b = 0, uint32_t c = 0, uint32_t d = 0) {
    const uint32_t to = ld(ld(obj) + slot);
    return call([to](PPCContext &ctx, uint8_t *base) { REX_CALL_INDIRECT_FUNC(to); }, obj, b, c, d);
  };
  int made = 0, there = 0, failed = 0;
  const bool keep_object = sceIoGetstat("ux0:data/bejeweled3/fxckeep1.txt", &st) >= 0, keep_all = sceIoGetstat("ux0:data/bejeweled3/fxckeep2.txt", &st) >= 0;  // test
  for (const auto &s : source) {
    uint64_t key = 0;
    if (s.empty()) { ++failed; continue; }
    if (const uint32_t have = Bj3FxcFind(s.data(), uint32_t(s.size()), &key)) {
      std::vector<uint8_t> drop(have);
      Bj3FxcTake(drop.data());
      ++there;
      continue;
    }
    const uint32_t text = call(sub_82316958, uint32_t(s.size()) + 16);
    if (!text) { ++failed; continue; }
    std::memcpy(::rex::memory::GuestPtr(base, text), s.data(), s.size());
    for (uint32_t va : {object, buffer, error}) st32(va, 0);
    call(__imp__sub_8255B070, lock);
    bool ok = int32_t(call(__imp__sub_825FC750, text, uint32_t(s.size()), 0, 0, 256, object, error)) >= 0 && ld(object);
    if (ok) ok = int32_t(method(ld(object), 244, 256, buffer, error)) >= 0 && ld(buffer);
    if (ok) {
      const uint32_t out = ld(buffer), size = method(out, 16), data = method(out, 12);
      Bj3FxcSave(key, ::rex::memory::GuestPtr(base, data), size);
      ++made;
    } else {
      ++failed;
    }
    for (uint32_t va : {error, buffer, object})
      if (const uint32_t o = ld(va); o && !(va == object && keep_object) && !keep_all) method(o, 8);  // Release
    call(__imp__sub_8255B0D0, lock);
    call(sub_825DD3B8, text);
  }
  ctx = saved;
  if (!failed) {
    const SceUID fd = sceIoOpen(kDone, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0666);
    if (fd >= 0) sceIoClose(fd);
  }
  REXLOG_INFO("[intro] the game's effects: {} compiled and kept, {} there already, {} failed, {:.2f} s", made, there, failed, (Now() - t0) / 1e6);
}
#endif

// The game's own movie player, refused (E_INVALIDARG, as it answers without XAudio).
REX_EXTERN(__imp__sub_82316FF8);
REX_HOOK_RAW(sub_82316FF8) {
  g_guest.store(base, std::memory_order_release);
  if (!REXCVAR_GET(bejeweled3_intro_skip)) {
    __imp__sub_82316FF8(ctx, base);
    return;
  }
#if REX_PLATFORM_VITA
  CompileEffects(ctx, base);
#endif
  ctx.r3.s64 = int32_t(0x80070057u);
}
