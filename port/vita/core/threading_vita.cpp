/*
 * Threading filler for the PS Vita (threading_vita.h): thread ids, priority and core placement on SceKernel calls,
 * a pthread_t -> SceUID registry, robust-mutex stubs. Follows threading_switch.cpp.
 */
#include <rex/platform.h>

static_assert(REX_PLATFORM_VITA, "This file is PS Vita-only");

#include "threading_vita.h"

#include <psp2/kernel/cpu.h>
#include <psp2/kernel/threadmgr.h>

#include <cerrno>
#include <cstring>
#include <mutex>
#include <unordered_map>

namespace {

// pthread_t -> SceUID. Pthread-embedded does not expose the SceUID of another thread, and the SDK changes the
// priority and cores of other threads (guest thread layout), so each guest thread registers itself
// (xthread.cpp). Touched at thread start and exit only.
struct Registry {
  std::mutex m;
  std::unordered_map<uint32_t, RexSwitchHandle> map;
};

Registry& registry() {
  static Registry r;
  return r;
}

uint32_t Key(pthread_t t) {
  uint32_t k = 0;
  static_assert(sizeof(t) <= sizeof(k) || sizeof(t) == 8, "pthread_t size");
  std::memcpy(&k, &t, sizeof(k) < sizeof(t) ? sizeof(k) : sizeof(t));
  return k;
}

constexpr int kSwitchNormalPriority = 0x2C;
constexpr int kVitaDefaultUserPriority = 0x10000100;  // SCE_KERNEL_DEFAULT_PRIORITY_USER

int VitaPriority(int switch_priority) {
  return kVitaDefaultUserPriority + (switch_priority - kSwitchNormalPriority);
}

// Bits 0-2 of a core mask (core n) -> the Vita's user core bits.
int VitaMask(unsigned long long mask) {
  return static_cast<int>((mask & 0x7ull) << 16);
}

}  // namespace

extern "C" {

int pthread_mutexattr_setrobust(pthread_mutexattr_t*, int robustness) {
  // No robust mutexes on the Vita: a thread dying with a lock held is a fatal error anyway in this runtime.
  return robustness == PTHREAD_MUTEX_STALLED ? 0 : 0;
}

int pthread_mutexattr_getrobust(const pthread_mutexattr_t*, int* robustness) {
  if (robustness) *robustness = PTHREAD_MUTEX_STALLED;
  return 0;
}

int pthread_mutex_consistent(pthread_mutex_t*) {
  return 0;
}

void RexSwitchRegisterCurrentThread(void) {
  auto& r = registry();
  std::lock_guard<std::mutex> lock(r.m);
  r.map[Key(pthread_self())] = sceKernelGetThreadId();
}

void RexSwitchUnregisterCurrentThread(void) {
  auto& r = registry();
  std::lock_guard<std::mutex> lock(r.m);
  r.map.erase(Key(pthread_self()));
}

RexSwitchHandle RexSwitchHandleFor(pthread_t thread) {
  if (pthread_equal(thread, pthread_self())) return sceKernelGetThreadId();
  auto& r = registry();
  std::lock_guard<std::mutex> lock(r.m);
  auto it = r.map.find(Key(thread));
  return it == r.map.end() ? REX_SWITCH_INVALID_HANDLE : it->second;
}

// The Vita has no user-mode call that suspends another thread. Guest suspension of another thread
// (NtSuspendThread) is not used by Bejeweled 3 on the paths measured; if it ever is, threading_posix.cpp sees
// EPERM and reports the suspension as failed instead of claiming it worked (as the Switch's comment warns).
int RexSwitchPauseThread(pthread_t thread) {
  return pthread_equal(thread, pthread_self()) ? 0 : EPERM;
}

int RexSwitchResumeThread(pthread_t thread) {
  return pthread_equal(thread, pthread_self()) ? 0 : EPERM;
}

uint32_t RexSwitchCurrentThreadId(void) {
  return static_cast<uint32_t>(sceKernelGetThreadId());
}

void RexSwitchSetCurrentThreadPriority(int priority) {
  sceKernelChangeThreadPriority(0, VitaPriority(priority));
}

bool RexSwitchSetCurrentThreadPriorityOk(int priority) {
  return sceKernelChangeThreadPriority(0, VitaPriority(priority)) >= 0;
}

bool RexSwitchSetCurrentThreadCore(int core) {
  if (core < 0 || core > 2) return false;
  return sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_0 << core) >= 0;
}

bool RexSwitchPinCurrentThreadToCore(int core) {
  return RexSwitchSetCurrentThreadCore(core);
}

bool RexSwitchSetCurrentThreadMask(int preferred, unsigned long long mask) {
  const int m = VitaMask(mask);
  if (m == 0 || preferred < 0 || !(mask & (1ull << preferred))) return false;
  return sceKernelChangeThreadCpuAffinityMask(0, m) >= 0;
}

bool RexSwitchSetThreadMaskOf(void* native_handle, int preferred, unsigned long long mask) {
  pthread_t thread;
  std::memcpy(&thread, &native_handle, sizeof(thread) < sizeof(native_handle) ? sizeof(thread) : sizeof(native_handle));
  const RexSwitchHandle h = RexSwitchHandleFor(thread);
  const int m = VitaMask(mask);
  if (h == REX_SWITCH_INVALID_HANDLE || m == 0 || preferred < 0 || !(mask & (1ull << preferred))) return false;
  return sceKernelChangeThreadCpuAffinityMask(h, m) >= 0;
}

bool RexSwitchUnpinCurrentThread(int) {
  return sceKernelChangeThreadCpuAffinityMask(0, SCE_KERNEL_CPU_MASK_USER_ALL) >= 0;
}

int RexSwitchCurrentCore(void) {
  return sceKernelGetCpuId();
}

}  // extern "C"
