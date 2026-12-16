/**
 * @file        rex/core/exception_handler_vita.cpp
 * @brief       rex::arch::ExceptionHandler on the PS Vita, through kubridge's exception handler (v0.3)
 *
 * The Vita delivers no signals to a user process. kubridge (the port's hard requirement, OPTIMIZATIONS.md M1) lets
 * a process register a handler for data aborts, prefetch aborts and undefined instructions; it receives the faulting
 * thread's registers (KuKernelExceptionContext) and execution resumes from that context when it returns.
 *
 * Here the context is copied into a HostThreadContext (REX_ARCH_ARM32: r0-r15, CPSR, FPSCR, d0-d31), the SDK's
 * handlers run in order as on POSIX (exception_handler_posix.cpp), and their changes (resume pc, registers) are
 * copied back. Data aborts carry the fault address (FAR) and whether it was a write (DFSR bit 11, WnR).
 *
 * A fault no handler resolves is fatal. Nothing is logged from the handler itself (it runs on kubridge's exception
 * stack; whether system calls are safe there is not established): the thread resumes in RexVitaFatalFault, an
 * ordinary function that logs the fault and aborts.
 *
 * Not run on a console yet.
 */

#include <rex/platform.h>

static_assert(REX_PLATFORM_VITA, "This file is PS Vita-only");

#include <rex/exception_handler.h>

#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <utility>

#include <kubridge.h>
#include <psp2/kernel/processmgr.h>

#include <rex/logging.h>

extern "C" bool RexVitaSehNoteFault(uint32_t fault_address, bool data_abort);
extern "C" bool RexVitaCommitOnTouch(uintptr_t address);  // memory_vita.cpp

namespace {

struct FatalInfo {
  uint32_t pc, lr, sp, far, fsr, type;
};
thread_local FatalInfo t_fatal;
// Set once a thread is sent to RexVitaFatalFault: a second fault on it (while logging) ends the process at once.
thread_local bool t_in_fatal = false;

}  // namespace

extern "C" [[noreturn]] void RexVitaFatalFault(void) {
  const FatalInfo& f = t_fatal;
  // The load address of this function: minus its ELF address (nm) gives the module's load offset for pc/lr.
  REXSYS_ERROR("Unhandled {} at pc 0x{:08X} (lr 0x{:08X}, sp 0x{:08X}): address 0x{:08X}, FSR 0x{:08X} "
               "[RexVitaFatalFault at 0x{:08X}]",
               f.type == KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT        ? "data abort"
               : f.type == KU_KERNEL_EXCEPTION_TYPE_PREFETCH_ABORT ? "prefetch abort"
                                                                   : "undefined instruction",
               f.pc, f.lr, f.sp, f.far, f.fsr,
               static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&RexVitaFatalFault)));
  // Not std::abort(): VitaSDK's abort -> raise -> kill ends in a udf, an undefined-instruction exception this
  // handler sent back here, ~7,900 times down the stack until the console hung (first run on hardware, 2026-12-15).
  sceKernelExitProcess(1);
  for (;;) {
  }
}

// A fault while RexVitaFatalFault runs: no logging (it may be what faulted), the process ends.
extern "C" [[noreturn]] void RexVitaExitNow(void) {
  sceKernelExitProcess(2);
  for (;;) {
  }
}

namespace rex::arch {

namespace {

constexpr size_t kMaxHandlerCount = 8;
std::pair<ExceptionHandler::Handler, void*> handlers_[kMaxHandlerCount];
bool installed_ = false;
KuKernelExceptionHandler previous_[3] = {};

void ToHost(const KuKernelExceptionContext* k, HostThreadContext* h) {
  const SceUInt32* r = &k->r0;
  for (int i = 0; i < 16; ++i) h->r[i] = r[i];
  h->cpsr = k->SPSR;
  h->fpscr = k->FPSCR;
  std::memcpy(h->d, k->vfpRegisters, sizeof(h->d));
}

void FromHost(const HostThreadContext* h, KuKernelExceptionContext* k) {
  SceUInt32* r = &k->r0;
  for (int i = 0; i < 16; ++i) r[i] = h->r[i];
  k->FPSCR = h->fpscr;
  std::memcpy(k->vfpRegisters, h->d, sizeof(h->d));
}

void Dispatch(KuKernelExceptionContext* k) {
  HostThreadContext host{};
  ToHost(k, &host);
  Exception ex;
  if (k->exceptionType == KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT) {
    const bool write = (k->FSR >> 11) & 1;  // DFSR.WnR
    ex.InitializeAccessViolation(&host, k->FAR,
                                 write ? Exception::AccessViolationOperation::kWrite
                                       : Exception::AccessViolationOperation::kRead);
  } else {
    ex.InitializeIllegalInstruction(&host);
  }
  for (size_t i = 0; i < kMaxHandlerCount && handlers_[i].first; ++i) {
    if (handlers_[i].first(&ex, handlers_[i].second)) {
      FromHost(&host, k);
      return;
    }
  }
  // Guest memory touched before it was allocated: backed now and retried, as the PC's read-write window allows
  // (memory_vita.cpp). After the registered handlers, so MMIO accesses still reach theirs.
  if (k->exceptionType == KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT && !t_in_fatal && RexVitaCommitOnTouch(k->FAR)) {
    return;
  }
  uint32_t target;
  if (t_in_fatal) {
    target = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&RexVitaExitNow));
  } else {
    t_in_fatal = true;
    RexVitaSehNoteFault(k->FAR, k->exceptionType == KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT);
    t_fatal = {k->pc, k->lr, k->sp, k->FAR, k->FSR, k->exceptionType};
    // Resume in RexVitaFatalFault, Thumb state (the build is -mthumb; bit 0 of its address is set).
    target = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&RexVitaFatalFault));
  }
  k->pc = target & ~1u;
  if (target & 1u) {
    k->SPSR |= 1u << 5;  // CPSR.T
  } else {
    k->SPSR &= ~(1u << 5);
  }
  k->SPSR &= ~0x0600FC00u;  // clear the IT state, so the first instructions are not conditional
}

void OnDataAbort(KuKernelExceptionContext* k) {
  Dispatch(k);
}
void OnPrefetchAbort(KuKernelExceptionContext* k) {
  Dispatch(k);
}
void OnUndefined(KuKernelExceptionContext* k) {
  Dispatch(k);
}

}  // namespace

void ExceptionHandler::Install(Handler fn, void* data) {
  if (!installed_) {
    const int a = kuKernelRegisterExceptionHandler(KU_KERNEL_EXCEPTION_TYPE_DATA_ABORT, OnDataAbort,
                                                   &previous_[0], nullptr);
    const int b = kuKernelRegisterExceptionHandler(KU_KERNEL_EXCEPTION_TYPE_PREFETCH_ABORT, OnPrefetchAbort,
                                                   &previous_[1], nullptr);
    const int c = kuKernelRegisterExceptionHandler(KU_KERNEL_EXCEPTION_TYPE_UNDEFINED_INSTRUCTION, OnUndefined,
                                                   &previous_[2], nullptr);
    if (a < 0 || b < 0 || c < 0) {
      REXSYS_ERROR("kuKernelRegisterExceptionHandler failed (0x{:08X} 0x{:08X} 0x{:08X}): kubridge v0.3+ needed",
                   static_cast<uint32_t>(a), static_cast<uint32_t>(b), static_cast<uint32_t>(c));
    }
    installed_ = true;
  }
  for (size_t i = 0; i < kMaxHandlerCount; ++i) {
    if (!handlers_[i].first) {
      handlers_[i] = {fn, data};
      return;
    }
  }
  REXSYS_ERROR("Too many exception handlers installed");
}

void ExceptionHandler::Uninstall(Handler fn, void* data) {
  for (size_t i = 0; i < kMaxHandlerCount; ++i) {
    if (handlers_[i].first == fn && handlers_[i].second == data) {
      for (; i < kMaxHandlerCount - 1; ++i) handlers_[i] = handlers_[i + 1];
      handlers_[kMaxHandlerCount - 1] = {nullptr, nullptr};
      break;
    }
  }
}

}  // namespace rex::arch
