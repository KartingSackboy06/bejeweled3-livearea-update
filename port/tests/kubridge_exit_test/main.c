/* kubridge exit test (port/OPTIMIZATIONS.md, Vita build): which kubridge use makes closing an app from the LiveArea
 * hang the shell. The bejeweled3 eboot froze the console at every quit (kernel alive: dimming, USB). Pick a test with
 * a button, then close the app from the LiveArea:
 *   (none)   blue     nothing (baseline)
 *   CROSS    green    kuKernelMemReserve 736 MB (address space only), as the guest window does
 *   SQUARE   yellow   reserve, then kuKernelMemCommit 4 MB in 64 KB chunks (written to)
 *   CIRCLE   cyan     reserve, commit, decommit and sceKernelFreeMemBlock before the quit
 *   TRIANGLE magenta  kuKernelRegisterExceptionHandler (3 types), no memory
 *   R        white    the alternative to commit: reserve 736 MB only to find free address space, free it (nothing
 *                     committed), then 64 ordinary 64 KB memblocks at fixed addresses in that range
 *                     (kuKernelAllocMemBlock, HAS_VBASE + HAS_PID), written to
 *   L        orange   the port's scheme at scale: a 736 MB placeholder reservation (never committed); 2000 chunks
 *                     of 64 KB "committed" by freeing the placeholder around each, re-reserving the pieces left and
 *                     right of it, and allocating an ordinary block at it (even chunks first, then odd: splits on
 *                     both sides); then 1000 of them decommitted (block freed, placeholder back). Logs counts, time.
 *                     Result: kernel panic after a few seconds (system restarted). Progress logged every 100 chunks.
 *   START    purple   no placeholders: find a 736 MB range at the TOP of user address space (a block at its first and last
 *                     chunk, freed),
 *                     then 2000 ordinary 64 KB blocks at fixed addresses there; 1000 freed again. Progress every 100.
 * A failed call turns the screen red. Log: ux0:data/kubridge_exit_test.txt */
#include <psp2/ctrl.h>
#include <psp2/display.h>
#include <psp2/io/fcntl.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/kernel/processmgr.h>
#include <kubridge.h>
#include <stdio.h>
#include <string.h>

#define W 960
#define H 544
static uint32_t *fb;

static void logmsg(const char *s) {
  SceUID f = sceIoOpen("ux0:data/kubridge_exit_test.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_APPEND, 0666);
  /* Synced to the card before going on: a kernel panic loses what the card driver still caches (tests 7, 8). */
  if (f >= 0) { sceIoWrite(f, s, strlen(s)); sceIoSyncByFd(f, 0); sceIoClose(f); sceIoSync("ux0:", 0); }
  sceClibPrintf("%s", s);
}
static void fill(uint32_t abgr) {
  for (int i = 0; i < 1024 * H; ++i) fb[i] = abgr;
}
static void handler(KuKernelExceptionContext *c) { (void)c; }

/* Test 7: placeholders (uncommitted kubridge reservations) and blocks, kept in two small tables. */
#define CH 0x10000u
#define NCH 2000
typedef struct { uintptr_t a, len; SceUID uid; } Ph;
static Ph ph[4 * NCH];
static int nph;
static SceUID blk[NCH];
static int ReservePh(uintptr_t a, uintptr_t len) {
  if (!len) return 0;
  void *at = (void *)a;
  SceUID u = kuKernelMemReserve(&at, len, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW);
  if (u < 0 || (uintptr_t)at != a) return u < 0 ? u : -1;
  ph[nph++] = (Ph){a, len, u};
  return 0;
}
static int FindPh(uintptr_t a) {
  for (int i = 0; i < nph; ++i)
    if (a >= ph[i].a && a < ph[i].a + ph[i].len) return i;
  return -1;
}
static int AllocAt(uintptr_t a, SceUID *out) {
  SceKernelAllocMemBlockKernelOpt o;
  memset(&o, 0, sizeof o);
  o.size = sizeof o;
  o.attr = 0x1 | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PID;
  o.field_C = (SceUInt32)a;
  o.pid = sceKernelGetProcessId();
  SceUID b = kuKernelAllocMemBlock("chunk", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, CH, &o);
  void *got = NULL;
  if (b < 0) return b;
  sceKernelGetMemBlockBase(b, &got);
  if ((uintptr_t)got != a) return -3;
  memset(got, 0x5A, CH);
  *out = b;
  return 0;
}
static int CommitChunk(uintptr_t a, int k) {
  int i = FindPh(a);
  if (i < 0) return -2;
  Ph p = ph[i];
  ph[i] = ph[--nph];
  int r = sceKernelFreeMemBlock(p.uid);
  if (r < 0) return r;
  if ((r = ReservePh(p.a, a - p.a)) < 0) return r;
  if ((r = ReservePh(a + CH, p.a + p.len - (a + CH))) < 0) return r;
  SceKernelAllocMemBlockKernelOpt o;
  memset(&o, 0, sizeof o);
  o.size = sizeof o;
  o.attr = 0x1 | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PID;
  o.field_C = (SceUInt32)a;
  o.pid = sceKernelGetProcessId();
  SceUID b = kuKernelAllocMemBlock("chunk", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, CH, &o);
  void *got = NULL;
  if (b < 0) return b;
  sceKernelGetMemBlockBase(b, &got);
  if ((uintptr_t)got != a) return -3;
  memset(got, 0x5A, CH);
  blk[k] = b;
  return 0;
}

int main(void) {
  char line[160];
  SceUID fbm = sceKernelAllocMemBlock("fb", SCE_KERNEL_MEMBLOCK_TYPE_USER_CDRAM_RW, 0x240000, NULL)  /* 1024 x 544 x 4 = 2.125 MB, in 256 KB units */;
  sceKernelGetMemBlockBase(fbm, (void **)&fb);
  SceDisplayFrameBuf d = {sizeof(d), fb, 1024, SCE_DISPLAY_PIXELFORMAT_A8B8G8R8, W, H};
  sceDisplaySetFrameBuf(&d, SCE_DISPLAY_SETBUF_NEXTFRAME);
  fill(0xFFFF4000);  /* blue */
  logmsg("--- start\n");
  sceCtrlSetSamplingMode(SCE_CTRL_MODE_DIGITAL);
  int done = 0;
  for (;;) {
    SceCtrlData pad;
    sceCtrlPeekBufferPositive(0, &pad, 1);
    if (!done && (pad.buttons & (SCE_CTRL_CROSS | SCE_CTRL_SQUARE | SCE_CTRL_CIRCLE))) {
      done = 1;
      void *base = NULL;
      SceUID r = kuKernelMemReserve(&base, 736u << 20, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW);
      snprintf(line, sizeof line, "reserve: uid 0x%08X base %p\n", (unsigned)r, base); logmsg(line);
      int ok = r >= 0;
      if (ok && !(pad.buttons & SCE_CTRL_CROSS)) {
        for (int i = 0; i < 64 && ok; ++i) {  /* 4 MB in 64 KB chunks, spread over the reservation */
          char *p = (char *)base + (size_t)i * (8u << 20);
          int c = kuKernelMemCommit(p, 0x10000, KU_KERNEL_PROT_READ | KU_KERNEL_PROT_WRITE, NULL);
          if (c < 0) { snprintf(line, sizeof line, "commit %d: 0x%08X\n", i, (unsigned)c); logmsg(line); ok = 0; }
          else memset(p, 0x5A, 0x10000);
        }
        logmsg(ok ? "commit: 64 x 64 KB ok\n" : "commit failed\n");
        if (ok && (pad.buttons & SCE_CTRL_CIRCLE)) {
          for (int i = 0; i < 64; ++i) kuKernelMemDecommit((char *)base + (size_t)i * (8u << 20), 0x10000);
          int f = sceKernelFreeMemBlock(r);
          snprintf(line, sizeof line, "decommit + free: 0x%08X\n", (unsigned)f); logmsg(line);
          ok = f >= 0;
        }
      }
      fill(!ok ? 0xFF0000FF : (pad.buttons & SCE_CTRL_CROSS) ? 0xFF00C000
                : (pad.buttons & SCE_CTRL_SQUARE) ? 0xFF00E0FF : 0xFFFFE000);
      logmsg("now close the app from the LiveArea\n");
    } else if (!done && (pad.buttons & SCE_CTRL_START)) {
      done = 1;
      fill(0xFF808080);
      int ok = 0, err = 0, at = -1, n = 0;
      uintptr_t base = 0;
      /* The free span of user address space, found with reserves at NO fixed address only (the lowest free range
         the kernel picks; safe in test 1): the largest size that succeeds, by halving the step. Fixed-address calls
         outside a known free range panicked the kernel (tests 7, 8 first version). The window goes at its top. */
      uintptr_t span_base = 0, span = 0;
      for (uintptr_t step = 0x40000000u; step >= 0x01000000u; step >>= 1) {
        void *at_ = NULL;
        snprintf(line, sizeof line, "  probe %u MB: calling kuKernelMemReserve\n", (unsigned)((span + step) >> 20));
        logmsg(line);
        SceUID u = kuKernelMemReserve(&at_, span + step, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW);
        snprintf(line, sizeof line, "  probe %u MB: 0x%08X at %p\n", (unsigned)((span + step) >> 20), (unsigned)u, at_);
        logmsg(line);
        if (u >= 0) {
          span += step;
          span_base = (uintptr_t)at_;
          sceKernelFreeMemBlock(u);
        }
      }
      if (span >= (736u << 20)) {
        ok = 1;
        base = span_base + span - (736u << 20);
      }
      snprintf(line, sizeof line, "START: free span %u MB at 0x%08X\n", (unsigned)(span >> 20), (unsigned)span_base);
      logmsg(line);
      snprintf(line, sizeof line, "START: top window %s at 0x%08X\n", ok ? "free" : "NOT FOUND", (unsigned)base);
      logmsg(line);
      SceInt64 t0 = sceKernelGetProcessTimeWide();
      for (int k = 0; k < NCH && ok; ++k) {
        if (k < 3) {
          snprintf(line, sizeof line, "  START: block %d at 0x%08X: calling\n", k, (unsigned)(base + (uintptr_t)k * CH));
          logmsg(line);
        }
        int r = AllocAt(base + (uintptr_t)k * CH, &blk[k]);
        if (r < 0) { ok = 0; err = r; at = k; break; }
        if ((++n % 100) == 0) {
          snprintf(line, sizeof line, "  START: %d blocks\n", n);
          logmsg(line);
        }
      }
      SceInt64 t1 = sceKernelGetProcessTimeWide();
      snprintf(line, sizeof line, "START: %d of %d blocks in %d ms, err 0x%08X at %d\n", n, NCH, (int)((t1 - t0) / 1000),
               (unsigned)err, at);
      logmsg(line);
      int fr = 0;
      for (int k = 0; k < n && ok; k += 2) {
        int r = sceKernelFreeMemBlock(blk[k]);
        if (r < 0) { ok = 0; err = r; at = k; break; }
        ++fr;
      }
      snprintf(line, sizeof line, "START: freed %d in %d ms, err 0x%08X\n", fr,
               (int)((sceKernelGetProcessTimeWide() - t1) / 1000), (unsigned)err);
      logmsg(line);
      fill(ok ? 0xFFFF0080 : 0xFF0000FF);
      logmsg("now close the app from the LiveArea\n");
    } else if (!done && (pad.buttons & SCE_CTRL_LTRIGGER)) {
      done = 1;
      fill(0xFF808080);  /* grey while it works */
      void *base = NULL;
      int ok = ReservePh(0, 0) == 0;
      SceUID u = kuKernelMemReserve(&base, 736u << 20, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW);
      if (u < 0) ok = 0; else ph[nph++] = (Ph){(uintptr_t)base, 736u << 20, u};
      SceInt64 t0 = sceKernelGetProcessTimeWide();
      int done_n = 0, err = 0, at = -1;
      for (int pass = 0; pass < 2 && ok; ++pass)
        for (int k = pass; k < NCH; k += 2) {
          int r = CommitChunk((uintptr_t)base + (uintptr_t)k * CH, k);
          if (r < 0) { ok = 0; err = r; at = k; break; }
          if ((++done_n % 100) == 0) {
            snprintf(line, sizeof line, "  L: %d chunks, %d placeholders\n", done_n, nph);
            logmsg(line);
          }
        }
      SceInt64 t1 = sceKernelGetProcessTimeWide();
      snprintf(line, sizeof line, "commit: %d of %d chunks in %d ms, placeholders %d, err 0x%08X at %d\n", done_n, NCH,
               (int)((t1 - t0) / 1000), nph, (unsigned)err, at);
      logmsg(line);
      int dec = 0;
      for (int k = 0; k < NCH && ok; k += 2) {  /* decommit the even ones: block freed, placeholder back */
        int r = sceKernelFreeMemBlock(blk[k]);
        if (r >= 0) r = ReservePh((uintptr_t)base + (uintptr_t)k * CH, CH);
        if (r < 0) { ok = 0; err = r; at = k; break; }
        ++dec;
      }
      SceInt64 t2 = sceKernelGetProcessTimeWide();
      snprintf(line, sizeof line, "decommit: %d in %d ms, placeholders %d, err 0x%08X at %d\n", dec,
               (int)((t2 - t1) / 1000), nph, (unsigned)err, at);
      logmsg(line);
      fill(ok ? 0xFF0080FF : 0xFF0000FF);
      logmsg("now close the app from the LiveArea\n");
    } else if (!done && (pad.buttons & SCE_CTRL_RTRIGGER)) {
      done = 1;
      void *base = NULL;
      SceUID r = kuKernelMemReserve(&base, 736u << 20, SCE_KERNEL_MEMBLOCK_TYPE_USER_RW);
      int f = r >= 0 ? sceKernelFreeMemBlock(r) : r;
      snprintf(line, sizeof line, "probe reserve: uid 0x%08X base %p, free 0x%08X\n", (unsigned)r, base, (unsigned)f);
      logmsg(line);
      int ok = r >= 0 && f >= 0;
      for (int i = 0; i < 64 && ok; ++i) {
        char *want = (char *)base + (size_t)i * (8u << 20);
        SceKernelAllocMemBlockKernelOpt o;
        memset(&o, 0, sizeof o);
        o.size = sizeof o;
        o.attr = 0x1 | SCE_KERNEL_ALLOC_MEMBLOCK_ATTR_HAS_PID;  /* HAS_VBASE | HAS_PID */
        o.field_C = (SceUInt32)(uintptr_t)want;
        o.pid = sceKernelGetProcessId();
        SceUID b = kuKernelAllocMemBlock("fixed", SCE_KERNEL_MEMBLOCK_TYPE_USER_RW, 0x10000, &o);
        void *got = NULL;
        if (b >= 0) sceKernelGetMemBlockBase(b, &got);
        if (b < 0 || got != want) {
          snprintf(line, sizeof line, "block %d: uid 0x%08X at %p (wanted %p)\n", i, (unsigned)b, got, want);
          logmsg(line);
          ok = 0;
        } else {
          memset(want, 0x5A, 0x10000);
        }
      }
      logmsg(ok ? "fixed blocks: 64 x 64 KB ok\n" : "fixed blocks failed\n");
      fill(ok ? 0xFFFFFFFF : 0xFF0000FF);
      logmsg("now close the app from the LiveArea\n");
    } else if (!done && (pad.buttons & SCE_CTRL_TRIANGLE)) {
      done = 1;
      int a = kuKernelRegisterExceptionHandler(KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT, handler, NULL, NULL);
      int b = kuKernelRegisterExceptionHandler(KU_KERNEL_EXCEPTION_TYPE_PREFETCH_ABORT, handler, NULL, NULL);
      int c = kuKernelRegisterExceptionHandler(KU_KERNEL_EXCEPTION_TYPE_UNDEFINED_INSTRUCTION, handler, NULL, NULL);
      snprintf(line, sizeof line, "handlers: 0x%08X 0x%08X 0x%08X\n", (unsigned)a, (unsigned)b, (unsigned)c); logmsg(line);
      fill((a < 0 || b < 0 || c < 0) ? 0xFF0000FF : 0xFFFF00FF);
      logmsg("now close the app from the LiveArea\n");
    }
    sceKernelDelayThread(16000);
  }
  return 0;
}
