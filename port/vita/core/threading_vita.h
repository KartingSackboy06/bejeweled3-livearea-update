/*
 * Threading filler for the PS Vita, the counterpart of threading_switch.h.
 *
 * threading_posix.cpp takes the Switch's newlib branches on the Vita too (no signals, no sys/syscall.h), and those
 * call a small set of helpers. They keep the Switch's names (RexSwitch*), so the shared code needs no third spelling;
 * the implementations are SceKernel calls (threading_vita.cpp).
 *
 * VitaSDK's pthreads (pthread-embedded) already have cpu_set_t, CPU_* and pthread_{get,set}affinity_np, which the
 * Switch shim had to provide. They lack the robust-mutex calls, stubbed here.
 *
 * Priorities: the Switch values (REX_SWITCH_PRIO_*, Horizon 0x2C = normal) map to Vita priorities relative to the
 * default user priority (SCE_KERNEL_DEFAULT_PRIORITY_USER, 0x10000100): Vita = default + (switch - 0x2C), lower is
 * more urgent on both. Cores: the three user cores 0-2 (SCE_KERNEL_CPU_MASK_USER_0 << core).
 */
#pragma once

#if defined(__vita__)

#include <pthread.h>
#include <sched.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef int32_t RexSwitchHandle;  // a SceUID
#define REX_SWITCH_INVALID_HANDLE ((RexSwitchHandle)0)

#ifndef SA_RESTART
#define SA_RESTART 0
#endif
#ifndef PTHREAD_MUTEX_STALLED
#define PTHREAD_MUTEX_STALLED 0
#endif
#ifndef PTHREAD_MUTEX_ROBUST
#define PTHREAD_MUTEX_ROBUST 1
#endif

int pthread_mutexattr_setrobust(pthread_mutexattr_t* attr, int robustness);
int pthread_mutexattr_getrobust(const pthread_mutexattr_t* attr, int* robustness);
int pthread_mutex_consistent(pthread_mutex_t* mutex);

void RexSwitchRegisterCurrentThread(void);
void RexSwitchUnregisterCurrentThread(void);
RexSwitchHandle RexSwitchHandleFor(pthread_t thread);
/* Names a thread in the CPU report of the stats line (vita_runtime.c). */
void RexVitaNameThread(int uid, const char* name);
int RexSwitchPauseThread(pthread_t thread);
int RexSwitchResumeThread(pthread_t thread);

#define REX_SWITCH_PRIO_AUDIO   0x2B
#define REX_SWITCH_PRIO_PRESENT 0x2C
#define REX_SWITCH_PRIO_GUEST   0x3B

uint32_t RexSwitchCurrentThreadId(void);
void RexSwitchSetCurrentThreadPriority(int priority);
bool RexSwitchSetCurrentThreadPriorityOk(int priority);
bool RexSwitchSetCurrentThreadCore(int core);
bool RexSwitchPinCurrentThreadToCore(int core);
bool RexSwitchSetCurrentThreadMask(int preferred, unsigned long long mask);
bool RexSwitchSetThreadMaskOf(void* native_handle, int preferred, unsigned long long mask);
bool RexSwitchUnpinCurrentThread(int core);
int RexSwitchCurrentCore(void);

#ifdef __cplusplus
}
#endif

#endif  /* __vita__ */
