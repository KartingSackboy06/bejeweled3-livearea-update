#!/usr/bin/env python3
"""Vita, step 1 (port/OPTIMIZATIONS.md, Vita build): the SDK headers and the generated code compile for 32-bit ARM.

* platform.h: __vita__ is REX_PLATFORM_VITA, POSIX-like on newlib (REX_PLATFORM_LINUX too, as the Switch does), and
  32-bit ARM (REX_ARCH_ARM32) is allowed for it only.
* fpscr.h: the ARMv7 FPSCR (VFP): rounding mode in bits 22-23 and flush-to-zero in bit 24, as AArch64's FPCR without
  FZ16; vmrs/vmsr.
* intrinsics.h: portable versions of vsl/vslo/vsro (the ARM64 ones already go through memory).
* dynlib.h: no dynamic loading on the Vita.
* The generated pch's loop barrier: a full memory clobber on 32-bit (a 4 GB array type does not exist there, and in
  the compact window guest accesses are not inside one base-relative array).
Idempotent.
    python3 apply_vita_arm32.py [~/bj3vita]
"""
import pathlib, sys

root = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else pathlib.Path.home() / 'bj3vita')


def edit(rel, pairs):
    p = root / rel
    s = p.read_text()
    for old, new in pairs:
        if new in s:
            continue
        if s.count(old) != 1:
            sys.exit(f'{rel}: anchor found {s.count(old)} times: {old[:90]!r}')
        s = s.replace(old, new)
    p.write_text(s)
    print('patched', rel)


edit('sdk/include/rex/platform.h', [
    ('#elif defined(__SWITCH__)\n',
     '#elif defined(__vita__)\n'
     '// PS Vita (VitaSDK, newlib): POSIX-like as the Switch is (pthreads, BSD sockets); no mmap, ucontext or dlfcn:\n'
     '// those are REX_PLATFORM_VITA branches. 32-bit ARM (Cortex-A9).\n'
     '#define REX_PLATFORM_VITA 1\n'
     '#define REX_PLATFORM_LINUX 1\n'
     '#elif defined(__SWITCH__)\n'),
    ('#ifndef REX_PLATFORM_SWITCH\n#define REX_PLATFORM_SWITCH 0\n#endif\n',
     '#ifndef REX_PLATFORM_SWITCH\n#define REX_PLATFORM_SWITCH 0\n#endif\n'
     '#ifndef REX_PLATFORM_VITA\n#define REX_PLATFORM_VITA 0\n#endif\n'),
    ('#elif defined(_M_IX86) || defined(__i386__) || defined(_M_ARM) || defined(__arm__)\n'
     '#error Rex is not supported on 32-bit platforms.\n',
     '#elif defined(__vita__) && defined(__arm__)\n'
     '#define REX_ARCH_ARM32 1  // the Vita only: guest memory through the window table (port/OPTIMIZATIONS.md M2)\n'
     '#elif defined(_M_IX86) || defined(__i386__) || defined(_M_ARM) || defined(__arm__)\n'
     '#error Rex is not supported on 32-bit platforms.\n'),
])

edit('sdk/include/rex/platform/fpscr.h', [
    ('#else\n#error "Missing implementation for FPSCR."\n',
     '#elif defined(__arm__)\n'
     '// ARMv7 VFP FPSCR (the Vita): RMode bits 22-23 and FZ bit 24 as in AArch64\'s FPCR (no FZ16). NEON does not use\n'
     '// it (always round-to-nearest, flush-to-zero); scalar float code is VFP, so the guest\'s mode applies there.\n'
     'struct FPSCRPlatform {\n'
     '  static constexpr size_t RoundShift = 22;\n'
     '  static constexpr size_t RoundMaskVal = 3 << RoundShift;\n'
     '  static constexpr size_t FlushMask = (1 << 24);\n'
     '  // Nearest, Zero, +Infinity, -Infinity\n'
     '  static constexpr size_t GuestToHost[] = {0 << RoundShift, 3 << RoundShift, 1 << RoundShift,\n'
     '                                           2 << RoundShift};\n'
     '  static constexpr u32 ExceptionMask = (1 << 8) | (1 << 9) | (1 << 10) | (1 << 11) | (1 << 12) | (1 << 15);\n'
     '  static inline u32 getcsr() noexcept {\n'
     '    u32 csr;\n'
     '    __asm__ __volatile__("vmrs %0, fpscr" : "=r"(csr));\n'
     '    return csr;\n'
     '  }\n'
     '  static inline void setcsr(u32 csr) noexcept { __asm__ __volatile__("vmsr fpscr, %0" : : "r"(csr)); }\n'
     '  static inline void InitHostExceptions(u32& csr) noexcept { csr &= ~ExceptionMask; }\n'
     '};\n'
     '#else\n#error "Missing implementation for FPSCR."\n'),
])

edit('sdk/include/rex/ppc/intrinsics.h', [
    ('#else\n#error "Unsupported architecture for simde_mm_vsl (only x86_64 and ARM64 supported)"\n',
     '#else\n'
     '  // Portable (32-bit ARM): the same as the NEON version, in two 64-bit halves.\n'
     '  uint64_t vals[2], res[2];\n'
     '  simde_mm_storeu_si128((simde__m128i*)vals, a);\n'
     '  res[0] = vals[0] << shift;\n'
     '  res[1] = (vals[1] << shift) | (vals[0] >> (64 - shift));\n'
     '  return simde_mm_loadu_si128((const simde__m128i*)res);\n'),
    ('#else\n#error "Unsupported architecture for simde_mm_vslo (only x86_64 and ARM64 supported)"\n',
     '#else\n'
     '  uint8_t src[16];\n'
     '  uint8_t dst[16] = {0};\n'
     '  simde_mm_storeu_si128((simde__m128i*)src, a);\n'
     '  memcpy(dst + shift_bytes, src, 16 - shift_bytes);\n'
     '  return simde_mm_loadu_si128((const simde__m128i*)dst);\n'),
    ('#else\n#error "Unsupported architecture for simde_mm_vsro (only x86_64 and ARM64 supported)"\n',
     '#else\n'
     '  uint8_t src[16];\n'
     '  uint8_t dst[16] = {0};\n'
     '  simde_mm_storeu_si128((simde__m128i*)src, a);\n'
     '  memcpy(dst, src + shift_bytes, 16 - shift_bytes);\n'
     '  return simde_mm_loadu_si128((const simde__m128i*)dst);\n'),
])

edit('sdk/include/rex/platform/dynlib.h', [
    ('#elif REX_PLATFORM_SWITCH\n',
     '#elif REX_PLATFORM_VITA\n\n'
     '// No dynamic loading on the Vita: everything is linked statically.\n'
     'inline constexpr const char* kVulkanLoader = "";\n'
     'inline constexpr const char* kRenderDoc = "";\n'
     'inline constexpr const char* kSpirvToolsSdkPath = "";\n\n'
     '#elif REX_PLATFORM_SWITCH\n'),
])

edit('app/generated/default/bejeweled3_pch.h', [
    ('#if defined(REX_LOOP_BARRIER_FULL)\n#define REX_LOOP_BARRIER() __asm__ __volatile__("" ::: "memory")\n',
     '#if defined(REX_LOOP_BARRIER_FULL) || defined(__arm__)  // 32-bit: no 4 GB array type (port: Vita)\n'
     '#define REX_LOOP_BARRIER() __asm__ __volatile__("" ::: "memory")\n'),
])
edit('sdk/include/rex/thread/fiber.h', [
    ('#if REX_PLATFORM_SWITCH\n#include <cstdint>\n#include <vector>\n',
     '#if REX_PLATFORM_SWITCH || REX_PLATFORM_VITA  // no <ucontext.h> on either\n#include <cstdint>\n#include <vector>\n'),
    ('#if REX_PLATFORM_SWITCH\n/// First C++ code that runs on a new Horizon fiber.',
     '#if REX_PLATFORM_SWITCH || REX_PLATFORM_VITA\n/// First C++ code that runs on a new Horizon fiber.'),
    ('#elif REX_PLATFORM_SWITCH\n public:\n',
     '#elif REX_PLATFORM_VITA\n'
     ' public:\n'
     '  /// AAPCS (32-bit) callee-saved registers; fiber_vita.cpp reads them at fixed offsets.\n'
     '  struct Context {\n'
     '    uint32_t r4, r5, r6, r7, r8, r9, r10, r11;\n'
     '    uint32_t sp;\n'
     '    uint32_t lr;  // where bx lr returns to\n'
     '    uint64_t d8, d9, d10, d11, d12, d13, d14, d15;\n'
     '  };\n\n'
     ' private:\n'
     '  Context context_{};\n'
     '  std::vector<uint8_t> stack_;\n'
     '  void (*entry_)(void*) = nullptr;\n'
     '  void* arg_ = nullptr;\n'
     '  bool is_thread_fiber_ = false;\n\n'
     '  friend void ::rex_fiber_trampoline(void);\n'
     '#elif REX_PLATFORM_SWITCH\n public:\n'),
])
print('done')
