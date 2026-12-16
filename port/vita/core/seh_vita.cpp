/**
 * @file        rex/core/seh_vita.cpp
 * @brief       SEH interface (rex/platform/seh.h) for the PS Vita
 *
 * The Switch's reasoning (seh_switch.cpp) holds here too: there are no signals, the only fault entry point is
 * kubridge's exception handler (exception_handler_vita.cpp), which runs on its own stack and cannot throw, and this
 * port does not generate SEH scopes (generate_exception_handlers is off in app/overrides.toml). So a fault inside an
 * SEH scope is a fatal stop like any unresolved fault; the thread's SEH state records it for the crash report.
 */

#include <rex/platform.h>

static_assert(REX_PLATFORM_VITA, "This file is PS Vita-only");

#include <cstdint>
#include <cstdlib>

#include <rex/platform/exceptions.h>
#include <rex/platform/seh.h>

namespace rex::platform {

static thread_local SehThreadState tls_seh_state;
static thread_local bool tls_seh_active = false;

SehThreadState& seh_thread_state() {
  return tls_seh_state;
}

int seh_filter(u32 /*code*/, void* /*exception_pointers*/) {
  // Only used on Windows.
  return 0;
}

[[noreturn]] void seh_rethrow() {
  std::abort();
}

void seh_initialize() {
  // Nothing to install: exception_handler_vita.cpp is the only fault entry point and reports through
  // RexVitaSehNoteFault.
  g_seh_initialized.store(true);
}

bool& seh_active() {
  return tls_seh_active;
}

}  // namespace rex::platform

// Called by exception_handler_vita.cpp when no SDK handler resolved a fault: records it in the thread's SEH state
// (as seh_posix.cpp does before throwing) and returns false: the fault stays fatal.
extern "C" bool RexVitaSehNoteFault(uint32_t fault_address, bool data_abort) {
  if (!rex::platform::seh_active()) {
    return false;
  }
  auto& state = rex::platform::seh_thread_state();
  state.code = data_abort ? rex::SehException::ACCESS_VIOLATION : rex::SehException::ILLEGAL_INSTRUCTION;
  state.info[0] = 0;
  state.info[1] = fault_address;
  return false;
}
