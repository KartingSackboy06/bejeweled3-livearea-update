/*
 * Startup settings of the Vita build (from the vita-port skill's vita_runtime.c). Linked into the eboot as an object
 * (rexglue_vita.cmake), not from an archive: newlib reads _newlib_heap_size_user through a weak reference, which would
 * not pull it out of a library.
 *
 * Main memory (365 MB with ATTRIBUTE2=12) is shared by:
 *   - the newlib heap below (the host: renderer, caches, logs, FFmpeg): one memblock taken before main;
 *   - the guest's memory, committed page by page through kubridge as the game allocates (xmemory, memory_vita.cpp);
 *   - thread stacks and the GPU's memblocks (framebuffers in CDRAM do not count against main).
 * The guest touched ~390 MB on the PC (OPTIMIZATIONS.md M0), more than is left: M1 (compressed swap) is the plan for
 * that. This heap size is a starting point, to be measured on hardware.
 */
#if defined(__vita__)

#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/clib.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/power.h>
#include <stddef.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>

unsigned int _newlib_heap_size_user = 80 * 1024 * 1024;  /* renderer milestone 2: GPU buffers moved to plume_gxm's mapped heaps */
unsigned int sceLibcHeapSize = 4 * 1024 * 1024;
const unsigned int sceUserMainThreadStackSize = 2 * 1024 * 1024;

/* The clocks asked for at start (the [pace] report prints them). */
int rex_vita_clocks[4];

/* Before main (and after newlib's heap exists): clocks and the writable data folder (app0: is read-only). */
__attribute__((constructor)) static void rex_vita_runtime_init(void) {
  sceIoMkdir("ux0:data", 0777);
  sceIoMkdir("ux0:data/bejeweled3", 0777);
  /* Clocks: the console's stock ones (CPU 333, bus 111, GPU 111, crossbar 111 MHz), the target the port is tuned for.
     ux0:data/bejeweled3/clocks.txt ("cpu bus gpu xbar" in MHz, e.g. "444 222 222 166") overrides them, for
     comparisons on the same build. The clocks the system gives are logged. */
  int clk[4] = {333, 111, 111, 111};
  SceUID fd = sceIoOpen("ux0:data/bejeweled3/clocks.txt", SCE_O_RDONLY, 0);
  if (fd >= 0) {
    char buf[64] = {0};
    sceIoRead(fd, buf, sizeof(buf) - 1);
    sceIoClose(fd);
    int v[4];
    if (sscanf(buf, "%d %d %d %d", &v[0], &v[1], &v[2], &v[3]) == 4) memcpy(clk, v, sizeof(clk));
  }
  scePowerSetArmClockFrequency(clk[0]);
  scePowerSetBusClockFrequency(clk[1]);
  scePowerSetGpuClockFrequency(clk[2]);
  scePowerSetGpuXbarClockFrequency(clk[3]);
  /* Only the request is logged: scePowerGet*ClockFrequency this early left Vita3K's renderer white. */
  rex_vita_clocks[0] = clk[0]; rex_vita_clocks[1] = clk[1]; rex_vita_clocks[2] = clk[2]; rex_vita_clocks[3] = clk[3];
  sceClibPrintf("bejeweled3-vita: clocks %d/%d/%d/%d MHz (CPU/bus/GPU/xbar)\n", clk[0], clk[1], clk[2], clk[3]);
  /* The runtime's "executable folder" is "." on the Vita (filesystem_posix.cpp): everything is relative to here. */
  chdir("ux0:data/bejeweled3");
  sceClibPrintf("bejeweled3-vita: heap %u MiB, main stack %u KiB\n", _newlib_heap_size_user >> 20,
                sceUserMainThreadStackSize >> 10);
  /* FPSCR.DN (bit 25, default NaN) off, as fpscr.h's InitHostExceptions does for the guest threads: with it on, every
     NaN result loses its payload, where the 360 and the x86 reference keep it (the instruction-forms self-check runs
     on this thread; port/patches/apply_vita_fpscr_dn.py). The value found is logged: it is the OS's (or Vita3K's). */
  unsigned int fpscr;
  __asm__ __volatile__("vmrs %0, fpscr" : "=r"(fpscr));
  sceClibPrintf("bejeweled3-vita: FPSCR at start %08X\n", fpscr);
  fpscr &= ~(1u << 25);
  __asm__ __volatile__("vmsr fpscr, %0" : : "r"(fpscr));
}

/* What fills the newlib heap (console run 4: 93 of 95 MB in use before the game's graphics were set up). Every
   allocation of 1 MB or more is recorded with its caller (first 96); RexVitaBigAllocs() hands them to the [mem] log
   line (memory_vita.cpp). Caller addresses are load addresses: minus the load offset the fault log prints, they are
   ELF addresses (addr2line). Linked with --wrap=malloc,calloc,realloc,memalign (rexglue_vita.cmake). */
void *__real_malloc(size_t);
void *__real_calloc(size_t, size_t);
void *__real_realloc(void *, size_t);
void *__real_memalign(size_t, size_t);
int __real_posix_memalign(void **, size_t, size_t);
void __real_free(void *);
void *__real__Znwj(size_t);
void *__real__Znaj(size_t);
size_t malloc_usable_size(void *);

typedef struct { uint32_t size, caller; } RexBigAlloc;
static RexBigAlloc g_big[96];
static volatile unsigned g_big_n;

/* Live allocations of 64 KB or more (2026-12-16: the heap climbs from 63 to 75+ MB over a few levels and the game ends
   in std::bad_alloc): pointer, size and caller in an open-addressing table, removed on free. RexVitaHeapReport sums
   them by caller for the [gxm] stats line. operator new's own callers replace "operator new" as the caller. */
#define REX_LIVE_MIN (64u << 10)
#define REX_LIVE_SLOTS 4096u
typedef struct { uintptr_t ptr; uint32_t size, caller; } RexLive;
static RexLive g_live[REX_LIVE_SLOTS];
static volatile int g_live_lock;
static void live_lock(void) { while (__atomic_test_and_set(&g_live_lock, __ATOMIC_ACQUIRE)) {} }
static void live_unlock(void) { __atomic_clear(&g_live_lock, __ATOMIC_RELEASE); }
static unsigned live_hash(uintptr_t p) { return (unsigned)((p >> 4) * 2654435761u) % REX_LIVE_SLOTS; }
static void live_add(void *p, size_t n, void *caller) {
  if (!p || n < REX_LIVE_MIN) return;
  live_lock();
  unsigned h = live_hash((uintptr_t)p), free_slot = REX_LIVE_SLOTS;
  for (unsigned k = 0; k < REX_LIVE_SLOTS; ++k, h = (h + 1) % REX_LIVE_SLOTS) {
    if (g_live[h].ptr == (uintptr_t)p) { free_slot = h; break; }
    if (g_live[h].ptr == 0 || g_live[h].ptr == 1) { if (free_slot == REX_LIVE_SLOTS) free_slot = h; if (g_live[h].ptr == 0) break; }
  }
  if (free_slot < REX_LIVE_SLOTS) {
    g_live[free_slot].ptr = (uintptr_t)p;
    g_live[free_slot].size = (uint32_t)n;
    g_live[free_slot].caller = (uint32_t)(uintptr_t)caller;
  }
  live_unlock();
}
static void live_set_caller(void *p, void *caller) {
  live_lock();
  unsigned h = live_hash((uintptr_t)p);
  for (unsigned k = 0; k < REX_LIVE_SLOTS && g_live[h].ptr; ++k, h = (h + 1) % REX_LIVE_SLOTS)
    if (g_live[h].ptr == (uintptr_t)p) { g_live[h].caller = (uint32_t)(uintptr_t)caller; break; }
  live_unlock();
}
static void live_remove(void *p) {
  if (!p || malloc_usable_size(p) < REX_LIVE_MIN) return;
  live_lock();
  unsigned h = live_hash((uintptr_t)p);
  for (unsigned k = 0; k < REX_LIVE_SLOTS && g_live[h].ptr; ++k, h = (h + 1) % REX_LIVE_SLOTS)
    if (g_live[h].ptr == (uintptr_t)p) { g_live[h].ptr = 1; break; }  /* 1 = deleted (keeps probe chains) */
  live_unlock();
}

static void note_big(size_t n, void *caller, void *p) {
  live_add(p, n, caller);
  if (n < (1u << 20) || !p) return;
  const unsigned i = __atomic_fetch_add(&g_big_n, 1u, __ATOMIC_RELAXED);
  if (i < sizeof(g_big) / sizeof(g_big[0])) {
    g_big[i].size = (uint32_t)n;
    g_big[i].caller = (uint32_t)(uintptr_t)caller;
  }
}
void *__wrap_malloc(size_t n) {
  void *p = __real_malloc(n);
  note_big(n, __builtin_return_address(0), p);
  return p;
}
void *__wrap_calloc(size_t a, size_t b) {
  void *p = __real_calloc(a, b);
  note_big(a * b, __builtin_return_address(0), p);
  return p;
}
void *__wrap_realloc(void *q, size_t n) {
  live_remove(q);
  void *p = __real_realloc(q, n);
  note_big(n, __builtin_return_address(0), p);
  return p;
}
void *__wrap_memalign(size_t a, size_t n) {
  void *p = __real_memalign(a, n);
  note_big(n, __builtin_return_address(0), p);
  return p;
}
int __wrap_posix_memalign(void **out, size_t a, size_t n) {
  const int r = __real_posix_memalign(out, a, n);
  if (r == 0) note_big(n, __builtin_return_address(0), *out);
  return r;
}
void __wrap_free(void *p) {
  live_remove(p);
  __real_free(p);
}
void *__wrap__Znwj(size_t n) {
  void *p = __real__Znwj(n);
  if (n >= REX_LIVE_MIN) live_set_caller(p, __builtin_return_address(0));
  return p;
}
void *__wrap__Znaj(size_t n) {
  void *p = __real__Znaj(n);
  if (n >= REX_LIVE_MIN) live_set_caller(p, __builtin_return_address(0));
  return p;
}
/* Copies up to `max` records; returns how many large allocations there were in all. */
unsigned RexVitaBigAllocs(uint32_t *sizes, uint32_t *callers, unsigned max) {
  const unsigned n = g_big_n, k = n < max ? n : max;
  for (unsigned i = 0; i < k && i < sizeof(g_big) / sizeof(g_big[0]); ++i) {
    sizes[i] = g_big[i].size;
    callers[i] = g_big[i].caller;
  }
  return n;
}
/* Live allocations of 64 KB+ summed by caller, largest first: "<total KB> live in <n>: <caller>=<KB>x<count> ...".
   Callers are load addresses (minus the eboot's load base = ELF address for addr2line). */
int RexVitaHeapReport(char *out, int cap, int top) {
  static uint32_t callers[512], kb[512], cnt[512];
  unsigned nc = 0, total = 0, n = 0;
  live_lock();
  for (unsigned i = 0; i < REX_LIVE_SLOTS; ++i) {
    if (g_live[i].ptr <= 1) continue;
    total += g_live[i].size >> 10; ++n;
    unsigned j = 0;
    while (j < nc && callers[j] != g_live[i].caller) ++j;
    if (j == nc) { if (nc == 512) continue; callers[nc] = g_live[i].caller; kb[nc] = 0; cnt[nc] = 0; ++nc; }
    kb[j] += g_live[i].size >> 10; cnt[j]++;
  }
  live_unlock();
  int w = snprintf(out, cap, "%u KB live in %u blocks of 64 KB+:", total, n);
  for (int t = 0; t < top && w < cap; ++t) {
    unsigned best = nc;
    for (unsigned j = 0; j < nc; ++j) if (kb[j] && (best == nc || kb[j] > kb[best])) best = j;
    if (best == nc) break;
    w += snprintf(out + w, cap - w, " %08X=%uKBx%u", (unsigned)callers[best], (unsigned)kb[best], (unsigned)cnt[best]);
    kb[best] = 0;
  }
  return w;
}

/* Thread CPU use (2026-12-16): every thread made through sceKernelCreateThread (pthreads, std::thread, SDL's audio
   thread) is recorded (linked with --wrap=sceKernelCreateThread), the main thread at load. RexVitaThreadReport gives
   each thread's share of one core since the last report, from the kernel's runClocks (microseconds of CPU time):
   "<name> <pct>% c<last core>" for those above 0.5%. For the console's first stats lines: where the CPU time goes. */
#define REX_MAX_THREADS 96
static SceUID g_threads[REX_MAX_THREADS];
static unsigned long long g_thread_prev[REX_MAX_THREADS];
static char g_thread_name[REX_MAX_THREADS][24];  /* the runtime's name (the kernel's is "pthread" for all pthreads) */
static volatile unsigned g_thread_n;
static volatile char g_thread_lock;

SceUID __real_sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int prio, SceSize stack,
                                    SceUInt attr, int affinity, const SceKernelThreadOptParam *opt);
/* C8 (2026-12-17, port/OPTIMIZATIONS.md): core 0 is the guest main thread's alone. Profile hw16: core 0 also ran the
   host main thread (~10%), the audio worker (~13%) and small threads, so the game thread got ~93% of it and shared
   its L1 caches; cores 1-2 had ~50% free. A thread created for "any core" now gets cores 1-2 (an explicit mask is
   kept; the guest main thread pins itself to core 0 as it starts, xthread.cpp). Off: ux0:data/bejeweled3/core0_shared
   exists. */
static int g_core0_shared = -1;
static int rex_core0_shared(void) {
  if (g_core0_shared < 0) {
    SceIoStat st;
    g_core0_shared = sceIoGetstat("ux0:data/bejeweled3/core0_shared", &st) >= 0;
  }
  return g_core0_shared;
}

SceUID __wrap_sceKernelCreateThread(const char *name, SceKernelThreadEntry entry, int prio, SceSize stack,
                                    SceUInt attr, int affinity, const SceKernelThreadOptParam *opt) {
  if ((affinity == 0 || affinity == SCE_KERNEL_CPU_MASK_USER_ALL) && !rex_core0_shared())
    affinity = SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2;
  const SceUID id = __real_sceKernelCreateThread(name, entry, prio, stack, attr, affinity, opt);
  if (id >= 0) {
    while (__atomic_test_and_set(&g_thread_lock, __ATOMIC_ACQUIRE)) {}
    unsigned slot = g_thread_n;
    for (unsigned i = 0; i < g_thread_n; ++i)  /* reuse the slot of a thread that is gone */
      if (g_threads[i] < 0) { slot = i; break; }
    if (slot < REX_MAX_THREADS) {
      g_threads[slot] = id;
      g_thread_prev[slot] = 0;
      g_thread_name[slot][0] = 0;
      if (slot == g_thread_n) g_thread_n = slot + 1;
    }
    __atomic_clear(&g_thread_lock, __ATOMIC_RELEASE);
  }
  return id;
}

__attribute__((constructor)) static void rex_record_main_thread(void) {
  g_threads[0] = sceKernelGetThreadId();
  memcpy(g_thread_name[0], "main", 5);
  g_thread_n = 1;
  /* C8: the host main thread leaves core 0 to the guest main thread. */
  if (!rex_core0_shared())
    sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_1 | SCE_KERNEL_CPU_MASK_USER_2);
}

/* The runtime's thread names (rex::thread set_name / set_current_thread_name), shown in RexVitaThreadReport. */
void RexVitaNameThread(int uid, const char *name) {
  if (uid <= 0 || !name) return;
  while (__atomic_test_and_set(&g_thread_lock, __ATOMIC_ACQUIRE)) {}
  for (unsigned i = 0; i < g_thread_n; ++i)
    if (g_threads[i] == uid) {
      unsigned k = 0;
      for (; name[k] && k < sizeof(g_thread_name[i]) - 1; ++k) g_thread_name[i][k] = name[k] == ' ' ? '_' : name[k];
      g_thread_name[i][k] = 0;
      break;
    }
  __atomic_clear(&g_thread_lock, __ATOMIC_RELEASE);
}

/* The runtime's name of a thread (the profiler's [prof] lines); 0 when it has none. */
int RexVitaThreadName(int uid, char *out, int cap) {
  int found = 0;
  if (cap <= 0) return 0;
  out[0] = 0;
  while (__atomic_test_and_set(&g_thread_lock, __ATOMIC_ACQUIRE)) {}
  for (unsigned i = 0; i < g_thread_n; ++i)
    if (g_threads[i] == uid && g_thread_name[i][0]) {
      snprintf(out, cap, "%s", g_thread_name[i]);
      found = 1;
      break;
    }
  __atomic_clear(&g_thread_lock, __ATOMIC_RELEASE);
  return found;
}

int RexVitaThreadReport(char *out, int cap) {
  static unsigned long long prev_wall;
  const unsigned long long wall = sceKernelGetProcessTimeWide();
  const unsigned long long span = prev_wall ? wall - prev_wall : 0;
  prev_wall = wall;
  int w = snprintf(out, cap, "CPU over %.1f s (100%% = one core):", span / 1e6);
  unsigned long long total = 0;
  while (__atomic_test_and_set(&g_thread_lock, __ATOMIC_ACQUIRE)) {}
  for (unsigned i = 0; i < g_thread_n && w < cap; ++i) {
    if (g_threads[i] < 0) continue;
    SceKernelThreadInfo info;
    memset(&info, 0, sizeof(info));
    info.size = sizeof(info);
    if (sceKernelGetThreadInfo(g_threads[i], &info) < 0) { g_threads[i] = -1; continue; }
    const unsigned long long run = info.runClocks;
    const unsigned long long d = run - g_thread_prev[i];
    g_thread_prev[i] = run;
    total += d;
    if (!span || d * 200 < span) continue;
    w += snprintf(out + w, cap - w, " %s %.0f%% c%d", g_thread_name[i][0] ? g_thread_name[i] : info.name, d * 100.0 / span, (int)info.lastExecutedCpuId);
  }
  __atomic_clear(&g_thread_lock, __ATOMIC_RELEASE);
  if (span && w < cap) w += snprintf(out + w, cap - w, "; all %.0f%%", total * 100.0 / span);
  return w;
}

#endif /* __vita__ */

/* The clocks now, for the [pace] lines (the player may change them mid-run with a plugin). */
int rex_vita_live_clock(int which) {
  switch (which) {
    case 0: return scePowerGetArmClockFrequency();
    case 1: return scePowerGetBusClockFrequency();
    case 2: return scePowerGetGpuClockFrequency();
    default: return scePowerGetGpuXbarClockFrequency();
  }
}
