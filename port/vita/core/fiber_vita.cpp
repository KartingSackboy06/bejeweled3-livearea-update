/**
 * @file        rex/core/fiber_vita.cpp
 * @brief       rex::thread::Fiber backend for the PS Vita (ARMv7, no ucontext)
 *
 * VitaSDK's newlib has no makecontext/swapcontext, so the switch is written by hand as on the Switch
 * (fiber_switch.cpp, which this follows). A cooperative switch only preserves what AAPCS (32-bit, hard float)
 * requires the callee to preserve:
 *
 *   r4-r11   integers (r7 is Thumb's frame pointer, r11 ARM's)
 *   sp       stack
 *   lr       return address: where the final bx lr goes
 *   d8-d15   VFP/NEON callee-saved registers
 *
 * The volatile registers (r0-r3, r12, d0-d7, d16-d31) were saved by the compiler before the call. FPSCR is not
 * switched: the guest's rounding mode is per thread, and fibers of one thread share it, as TLS (TPIDRURO) is shared.
 *
 * The assembly is ARM state (.arm) and returns with bx lr, so Thumb callers (the build is -mthumb) interwork: the
 * linker turns their bl into blx. A new fiber starts at rex_fiber_entry with r7, r11 and lr zero, so an unwinder
 * stops at its base.
 */

#include <rex/platform.h>

static_assert(REX_PLATFORM_VITA, "This file is PS Vita-only");

#include <rex/thread/fiber.h>

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <cstdlib>

namespace {

using Ctx = rex::thread::Fiber::Context;

// The assembly indexes by fixed offset; reordering Context fails here, not at run time.
static_assert(offsetof(Ctx, r4) == 0, "Context: r4 moved");
static_assert(offsetof(Ctx, r11) == 28, "Context: r11 moved");
static_assert(offsetof(Ctx, sp) == 32, "Context: sp moved");
static_assert(offsetof(Ctx, lr) == 36, "Context: lr moved");
static_assert(offsetof(Ctx, d8) == 40, "Context: d8 moved");
static_assert(offsetof(Ctx, d15) == 96, "Context: d15 moved");
static_assert(sizeof(Ctx) == 104, "Context: size changed");

}  // namespace

extern "C" {
/// Saves the caller's context in *from and resumes *to. Returns when someone switches back to *from.
void rex_fiber_swap(Ctx* from, Ctx* to);
/// First step of a new fiber: clears the frame pointers and lr, then enters rex_fiber_trampoline.
void rex_fiber_entry(void);
}

__asm__(
    ".text\n"
    ".syntax unified\n"
    ".arm\n"
    ".balign 4\n"
    ".global rex_fiber_swap\n"
    ".type rex_fiber_swap, %function\n"
    "rex_fiber_swap:\n"
    "    stmia r0, {r4-r11}\n"
    "    str   sp, [r0, #32]\n"
    "    str   lr, [r0, #36]\n"
    "    add   r2, r0, #40\n"
    "    vstmia r2, {d8-d15}\n"
    "    ldmia r1, {r4-r11}\n"
    "    ldr   sp, [r1, #32]\n"
    "    ldr   lr, [r1, #36]\n"
    "    add   r2, r1, #40\n"
    "    vldmia r2, {d8-d15}\n"
    "    bx    lr\n"
    ".size rex_fiber_swap, .-rex_fiber_swap\n"
    "\n"
    ".balign 4\n"
    ".global rex_fiber_entry\n"
    ".type rex_fiber_entry, %function\n"
    "rex_fiber_entry:\n"
    "    mov   r7, #0\n"
    "    mov   r11, #0\n"
    "    mov   lr, #0\n"
    "    ldr   r12, =rex_fiber_trampoline\n"
    "    bx    r12\n"
    ".ltorg\n"
    ".size rex_fiber_entry, .-rex_fiber_entry\n"
    ".thumb\n");

namespace rex::thread {

thread_local Fiber* Fiber::tls_current_ = nullptr;

Fiber* Fiber::ConvertCurrentThread() {
  auto* f = new Fiber();
  // Nothing to capture: the thread's context is saved the first time SwitchTo runs on it.
  f->is_thread_fiber_ = true;
  tls_current_ = f;
  return f;
}

Fiber* Fiber::Create(size_t stack_size, void (*entry)(void*), void* arg) {
  auto* f = new Fiber();
  f->entry_ = entry;
  f->arg_ = arg;
  f->stack_.resize(stack_size);

  // AAPCS: sp 8-byte aligned at a public interface; 16 kept, with 16 bytes free below the top.
  auto top = reinterpret_cast<uintptr_t>(f->stack_.data()) + f->stack_.size();
  top &= ~uintptr_t(15);
  top -= 16;

  f->context_.sp = static_cast<uint32_t>(top);
  f->context_.lr = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(&rex_fiber_entry));
  return f;
}

void Fiber::SwitchTo(Fiber* target) {
  Fiber* from = tls_current_;
  tls_current_ = target;
  rex_fiber_swap(&from->context_, &target->context_);
}

void Fiber::Destroy() {
  if (is_thread_fiber_) {
    tls_current_ = nullptr;
  } else {
    assert(this != tls_current_ && "Destroy on the fiber that is running");
  }
  delete this;
}

}  // namespace rex::thread

extern "C" [[noreturn]] void rex_fiber_trampoline(void) {
  // SwitchTo set tls_current_ before jumping here.
  rex::thread::Fiber* f = rex::thread::Fiber::Current();
  f->entry_(f->arg_);
  // entry_ must not return: this fiber's stack ends here.
  assert(false && "the entry function of a fiber has returned");
  std::abort();
}
