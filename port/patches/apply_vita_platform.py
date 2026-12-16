#!/usr/bin/env python3
"""Vita, step 3 (port/OPTIMIZATIONS.md, Vita build): source changes for the Vita platform layer.

* exception_handler.h: an ARM32 HostThreadContext (r0-r15, CPSR, FPSCR, d0-d31) and its pc accessors, filled by
  exception_handler_vita.cpp from kubridge's exception context.
* o1heap: O1HEAP_LAYOUT64 keeps the 64-bit heap layout on a 32-bit host (16-byte alignment and fragment header,
  576-byte instance), so the CRT heap hands the game the same guest addresses as on the PC; and O1HEAP_CLZ counts
  over size_t, not always 64 bits (log2Floor would be off by 32 on the Vita).
* threading_posix.cpp: the Switch's newlib branches (no signals, no sys/syscall.h) for the Vita too, with
  threading_vita.h; pthread_t is an integer there, so system_id keeps the generic cast.
* xmemory.cpp: the Vita always uses the compact window (M2), reserved through kubridge (rex::memory::AllocFixed,
  memory_vita.cpp) without committing anything: heaps commit what the guest allocates. No 4.5 GB file mapping.
* Small newlib / 32-bit fixes: <cstdarg> in string/buffer.h, std::min types in lz4_blocks, dirent without d_type,
  no X11 in window_sdl, RenderDoc's header, SIMDe's NEON aliases (only the AArch64 ones on ARMv7), MMIO decoding
  absent on ARM32 (an MMIO fault is fatal there, reported).
* mapped_memory_vita.cpp: the Switch's (read into RAM) with the platform test changed; vita_libc_supplement.c.
Idempotent.
    python3 apply_vita_platform.py [~/bj3vita]
"""
import pathlib, re, sys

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


# --- exception_handler.h: ARM32 context ---------------------------------------------------------------------------
edit('sdk/include/rex/exception_handler.h', [
    ('  vec128_t v[32];\n#endif  // REX_ARCH\n\n  static const char* GetRegisterName(HostRegister reg);',
     '  vec128_t v[32];\n'
     '#elif REX_ARCH_ARM32\n'
     '  // PS Vita (exception_handler_vita.cpp, from kubridge\'s KuKernelExceptionContext). r[13] sp, r[14] lr, r[15] pc.\n'
     '  uint32_t r[16];\n'
     '  uint32_t cpsr;\n'
     '  uint32_t fpscr;\n'
     '  uint64_t d[32];\n'
     '#endif  // REX_ARCH\n\n  static const char* GetRegisterName(HostRegister reg);'),
    ('#elif REX_ARCH_ARM64\n    return thread_context_->pc;\n#else',
     '#elif REX_ARCH_ARM64\n    return thread_context_->pc;\n#elif REX_ARCH_ARM32\n    return thread_context_->r[15];\n#else'),
    ('#elif REX_ARCH_ARM64\n    thread_context_->pc = pc;\n#else',
     '#elif REX_ARCH_ARM64\n    thread_context_->pc = pc;\n#elif REX_ARCH_ARM32\n    thread_context_->r[15] = uint32_t(pc);\n#else'),
])

# --- o1heap: 64-bit layout on a 32-bit host ----------------------------------------------------------------------
edit('sdk/thirdparty/o1heap/o1heap/o1heap.h', [
    ('#define O1HEAP_ALIGNMENT (sizeof(void*) * 2U)',
     '#if defined(O1HEAP_LAYOUT64)\n'
     '/// rexglue (PS Vita): the 64-bit layout on a 32-bit host, so the arena is carved exactly as on a 64-bit host.\n'
     '#define O1HEAP_ALIGNMENT 16U\n'
     '#else\n'
     '#define O1HEAP_ALIGNMENT (sizeof(void*) * 2U)\n'
     '#endif'),
])
edit('sdk/thirdparty/o1heap/o1heap/o1heap.c', [
    ('typedef struct FragmentHeader\n{\n    Fragment* next;       ///< Next fragment in address order; NULL if this is the last fragment.\n'
     '    uintptr_t prev_used;  ///< Prev pointer in upper bits, \'used\' flag in bit 0.\n} FragmentHeader;\n'
     'static_assert(sizeof(FragmentHeader) == sizeof(void*) * 2U, "Memory layout error");',
     '#if defined(O1HEAP_LAYOUT64) && (UINTPTR_MAX == 0xFFFFFFFFU)\n'
     '/// rexglue (PS Vita): each pointer padded to 8 bytes, as on a 64-bit host (O1HEAP_LAYOUT64).\n'
     'typedef struct FragmentHeader\n{\n    Fragment* next;\n    uint32_t  next_pad;\n'
     '    uintptr_t prev_used;\n    uint32_t  prev_used_pad;\n} FragmentHeader;\n'
     '#else\n'
     'typedef struct FragmentHeader\n{\n    Fragment* next;       ///< Next fragment in address order; NULL if this is the last fragment.\n'
     '    uintptr_t prev_used;  ///< Prev pointer in upper bits, \'used\' flag in bit 0.\n} FragmentHeader;\n'
     'static_assert(sizeof(FragmentHeader) == sizeof(void*) * 2U, "Memory layout error");\n'
     '#endif'),
    ('    Fragment* next_free;  // Next free fragment in the bin; NULL in the last one.\n'
     '    Fragment* prev_free;  // Same but points back; NULL in the first one.\n};',
     '    Fragment* next_free;  // Next free fragment in the bin; NULL in the last one.\n'
     '#if defined(O1HEAP_LAYOUT64) && (UINTPTR_MAX == 0xFFFFFFFFU)\n'
     '    uint32_t next_free_pad;\n'
     '#endif\n'
     '    Fragment* prev_free;  // Same but points back; NULL in the first one.\n};'),
    ('#define INSTANCE_SIZE_PADDED ((sizeof(O1HeapInstance) + O1HEAP_ALIGNMENT - 1U) & ~(O1HEAP_ALIGNMENT - 1U))',
     '#if defined(O1HEAP_LAYOUT64) && (UINTPTR_MAX == 0xFFFFFFFFU)\n'
     '/// rexglue (PS Vita): the instance footprint of a 64-bit host (measured there: 568 bytes, padded to 576), so the\n'
     '/// first fragment starts at the same arena offset.\n'
     '#define INSTANCE_SIZE_PADDED ((size_t) 576U)\n'
     '#else\n'
     '#define INSTANCE_SIZE_PADDED ((sizeof(O1HeapInstance) + O1HEAP_ALIGNMENT - 1U) & ~(O1HEAP_ALIGNMENT - 1U))\n'
     '#endif'),
])
edit('sdk/include/rex/o1heap_config.h', [
    ('#define O1HEAP_CLZ(x) ((uint8_t)__builtin_clzll((unsigned long long)(x)))',
     '// Leading zeros within size_t (o1heap\'s log2Floor subtracts them from size_t\'s width): on a 32-bit host the\n'
     '// 64-bit count is 32 too many.\n'
     '#define O1HEAP_CLZ(x) \\\n'
     '  ((uint8_t)(__builtin_clzll((unsigned long long)(x)) - (64U - (uint8_t)(sizeof(size_t) * 8U))))'),
])
edit('sdk/thirdparty/CMakeLists.txt', [
    ('add_library(o1heap STATIC\n    o1heap/o1heap/o1heap.c\n',
     'add_library(o1heap STATIC\n    o1heap/o1heap/o1heap.c\n'),
])
tp = root / 'sdk/thirdparty/CMakeLists.txt'
s = tp.read_text()
if 'O1HEAP_LAYOUT64' not in s:
    i = s.index('add_library(o1heap STATIC')
    j = s.index('\n\n', i)
    s = s[:j] + ('\nif(REXGLUE_PLATFORM_VITA)\n'
                 '    # 64-bit heap layout on the 32-bit Vita: the CRT heap returns the same guest addresses as on a PC.\n'
                 '    target_compile_definitions(o1heap PUBLIC O1HEAP_LAYOUT64=1)\nendif()') + s[j:]
    tp.write_text(s)
    print('patched sdk/thirdparty/CMakeLists.txt (o1heap layout)')

# --- threading_posix.cpp ----------------------------------------------------------------------------------------
p = root / 'sdk/src/core/threading_posix.cpp'
s = p.read_text()
if 'threading_vita.h' not in s:
    s = s.replace('#if defined(__SWITCH__)\n// Horizon has no sys/syscall.h. The shim provides affinity, priority, cpu_set_t\n'
                  '// and the thread id. See core/threading_switch.h.\n#include "threading_switch.h"\n#else',
                  '#if defined(__vita__)\n// The Vita: newlib like Horizon, no signals. Same helpers, core/threading_vita.h.\n'
                  '#include "threading_vita.h"\n'
                  '#elif defined(__SWITCH__)\n// Horizon has no sys/syscall.h. The shim provides affinity, priority, cpu_set_t\n'
                  '// and the thread id. See core/threading_switch.h.\n#include "threading_switch.h"\n#else', 1)
    assert 'threading_vita.h' in s
    keep = '#elif defined(__SWITCH__)\n  // pthread_t is a pointer in newlib'
    s = s.replace(keep, '#elif defined(__SWITCH__) && !defined(__vita__)\n  // pthread_t is a pointer in newlib')
    s = re.sub(r'#if defined\(__SWITCH__\)(?! \|\|)', '#if (defined(__SWITCH__) || defined(__vita__))', s)
    s = s.replace('#elif defined(__SWITCH__)\n  return RexSwitchCurrentThreadId();',
                  '#elif (defined(__SWITCH__) || defined(__vita__))\n  return RexSwitchCurrentThreadId();')
    s = s.replace('#if defined(__APPLE__) || defined(__SWITCH__)', '#if defined(__APPLE__) || defined(__SWITCH__) || defined(__vita__)')
    p.write_text(s)
    print('patched', p.relative_to(root))

# --- small fixes ------------------------------------------------------------------------------------------------
edit('sdk/include/rex/string/buffer.h', [
    ('#pragma once\n\n#include <cstdint>\n', '#pragma once\n\n#include <cstdarg>\n#include <cstdint>\n'),
])
edit('sdk/src/filesystem/lz4_blocks.cpp', [
    ('std::min(room, zxc_decompress_block_bound(length))',
     'std::min<uint64_t>(room, zxc_decompress_block_bound(length))'),
])
edit('sdk/src/filesystem/devices/host_path_index.cpp', [
    ('    l.is_directory = ent->d_type == DT_DIR;',
     '#if defined(__vita__)\n'
     '    l.is_directory = SCE_S_ISDIR(ent->d_stat.st_mode);  // VitaSDK\'s dirent: a SceIoStat, no d_type\n'
     '#else\n'
     '    l.is_directory = ent->d_type == DT_DIR;\n'
     '#endif'),
])
edit('sdk/src/ui/window_sdl.cpp', [
    ('#else\n#include <X11/Xlib-xcb.h>\n#include <rex/ui/surface_gnulinux.h>\n#endif',
     '#elif REX_PLATFORM_VITA\n// No native surface: the Vita\'s renderer draws through GXM (port/vita), SDL only gives events.\n'
     '#else\n#include <X11/Xlib-xcb.h>\n#include <rex/ui/surface_gnulinux.h>\n#endif'),
    ('#else\n  SDL_PropertiesID props = SDL_GetWindowProperties(sdl_window_);\n  if (allowed_types & Surface::kTypeFlag_WaylandSurface) {',
     '#elif REX_PLATFORM_VITA\n  (void)allowed_types;  // no surface (above)\n'
     '#else\n  SDL_PropertiesID props = SDL_GetWindowProperties(sdl_window_);\n  if (allowed_types & Surface::kTypeFlag_WaylandSurface) {'),
])
# newlib on the Vita: off_t is 64-bit with no *64 forms (as macOS, the Switch); dirent has no d_type (the stat taken
# just before says it).
edit('sdk/src/core/filesystem_posix.cpp', [
    ('#if defined(__APPLE__) || defined(__SWITCH__)\nusing rex_off64_t = off_t;',
     '#if defined(__APPLE__) || defined(__SWITCH__) || defined(__vita__)\nusing rex_off64_t = off_t;'),
    # The working folder is ux0:data/bejeweled3 (vita_runtime.c chdir): settings, logs and the user's game files are
    # there. "." keeps every path relative: libstdc++ does not know newlib's "ux0:" device roots (to it
    # "ux0:data/x" is relative, and absolute() would prepend the working folder: the Switch's sdmc: trap).
    ('#elif defined(__SWITCH__)\n  // Horizon has no /proc.',
     '#elif defined(__vita__)\n  return std::filesystem::path(".") / "eboot.bin";\n'
     '#elif defined(__SWITCH__)\n  // Horizon has no /proc.'),
    ('std::filesystem::path GetUserFolder() {\n#if defined(__SWITCH__)\n',
     'std::filesystem::path GetUserFolder() {\n#if defined(__vita__)\n  return std::filesystem::path(".");  // see GetExecutablePath\n'
     '#elif defined(__SWITCH__)\n'),
    ('    if (ent->d_type == DT_DIR) {\n      info.type = FileInfo::Type::kDirectory;',
     '#if defined(__vita__)\n    if (S_ISDIR(st.st_mode)) {  // VitaSDK\'s dirent has no d_type\n#else\n'
     '    if (ent->d_type == DT_DIR) {\n#endif\n      info.type = FileInfo::Type::kDirectory;'),
])
# pthread-embedded (VitaSDK): pthread_key_t is a pointer (TlsHandle, 32 bits on the Vita, holds it); no
# pthread_{get,set}name_np (a Vita thread's name is given when it is made: threading_vita) and no CPU_SETSIZE.
edit('sdk/src/core/threading_posix.cpp', [
    ('TlsHandle AllocateTlsHandle() {\n  auto key = static_cast<pthread_key_t>(-1);\n  auto res = pthread_key_create(&key, nullptr);\n'
     '  assert_zero(res);\n  assert_true(key != static_cast<pthread_key_t>(-1));\n  return static_cast<TlsHandle>(key);\n}\n',
     '#if defined(__vita__)\n'
     '// pthread-embedded\'s pthread_key_t is a pointer; TlsHandle (32 bits here) holds it.\n'
     'static inline pthread_key_t RexKey(uintptr_t v) { return reinterpret_cast<pthread_key_t>(v); }\n'
     'static inline TlsHandle RexTls(pthread_key_t k) { return static_cast<TlsHandle>(reinterpret_cast<uintptr_t>(k)); }\n'
     '#else\n'
     'static inline pthread_key_t RexKey(TlsHandle v) { return static_cast<pthread_key_t>(v); }\n'
     'static inline TlsHandle RexTls(pthread_key_t k) { return static_cast<TlsHandle>(k); }\n'
     '#endif\n\n'
     'TlsHandle AllocateTlsHandle() {\n  auto key = RexKey(TlsHandle(-1));\n  auto res = pthread_key_create(&key, nullptr);\n'
     '  assert_zero(res);\n  assert_true(key != RexKey(TlsHandle(-1)));\n  return RexTls(key);\n}\n'),
    ('  pthread_t thread_;\n', '  pthread_t thread_;\n#if defined(__vita__)\n  std::string vita_name_;\n#endif\n'),
    ('  return pthread_key_delete(static_cast<pthread_key_t>(handle)) == 0;',
     '  return pthread_key_delete(RexKey(handle)) == 0;'),
    ('  return reinterpret_cast<uintptr_t>(pthread_getspecific(static_cast<pthread_key_t>(handle)));',
     '  return reinterpret_cast<uintptr_t>(pthread_getspecific(RexKey(handle)));'),
    ('  return pthread_setspecific(static_cast<pthread_key_t>(handle), reinterpret_cast<void*>(value)) ==',
     '  return pthread_setspecific(RexKey(handle), reinterpret_cast<void*>(value)) =='),
    ('#else\n      if (pthread_getname_np(thread_, result.data(), result.size() - 1) != 0) {\n        assert_always();\n      }\n#endif',
     '#elif defined(__vita__)\n      std::strncpy(result.data(), vita_name_.c_str(), result.size() - 1);\n'
     '#else\n      if (pthread_getname_np(thread_, result.data(), result.size() - 1) != 0) {\n        assert_always();\n      }\n#endif'),
    ('#else\n      pthread_setname_np(thread_, std::string(name).c_str());\n#endif',
     '#elif defined(__vita__)\n      vita_name_ = name;  // kept for get_name; the kernel\'s name was given at creation\n'
     '#else\n      pthread_setname_np(thread_, std::string(name).c_str());\n#endif'),
    ('    auto cpu_count = std::min(CPU_SETSIZE, 64);',
     '#if defined(__vita__)\n    auto cpu_count = std::min(int(sizeof(cpu_set_t) * 8), 64);\n#else\n'
     '    auto cpu_count = std::min(CPU_SETSIZE, 64);\n#endif'),
    ('void set_current_thread_name(const std::string_view name) {\n#if defined(__APPLE__)\n  pthread_setname_np(std::string(name).c_str());\n#else',
     'void set_current_thread_name(const std::string_view name) {\n#if defined(__APPLE__)\n  pthread_setname_np(std::string(name).c_str());\n'
     '#elif defined(__vita__)\n  (void)name;  // the kernel\'s name was given at creation\n#else'),
])
# Host clock: the kernel's process time, microseconds (1 MHz). As on the Switch, not newlib's CLOCK_MONOTONIC_RAW,
# whose clock_getres on these runtimes is not a promise the formula can trust. Guest time is converted from these
# ticks with this frequency, so the game's own tick rate is unchanged.
edit('sdk/src/core/clock_posix.cpp', [
    ('#if REX_PLATFORM_SWITCH\n// Only the counter header',
     '#if REX_PLATFORM_VITA\n#include <psp2/kernel/processmgr.h>  // sceKernelGetProcessTimeWide\n#endif\n'
     '#if REX_PLATFORM_SWITCH\n// Only the counter header'),
    ('  return armGetSystemTickFreq();\n#else',
     '  return armGetSystemTickFreq();\n#elif REX_PLATFORM_VITA\n  return 1000000ull;  // sceKernelGetProcessTimeWide counts microseconds\n#else'),
    ('  return armGetSystemTick();\n#else',
     '  return armGetSystemTick();\n#elif REX_PLATFORM_VITA\n  return uint64_t(sceKernelGetProcessTimeWide());\n#else'),
])
# No run-time code loading on the Vita either: rexgpu-xenos is linked in (whole archive), as on the Switch.
edit('sdk/src/system/gpu_plugin_loader.cpp', [
    ('#if REX_PLATFORM_SWITCH\n}  // namespace rex::system\n',
     '#if REX_PLATFORM_SWITCH || REX_PLATFORM_VITA\n}  // namespace rex::system\n'),
])
# Opus: VitaSDK's static libopus, as the Switch links devkitPro's (no dlopen).
for rel in ('sdk/src/filesystem/opus_decoder.cpp', 'sdk/src/audio/xmo_opus.cpp'):
    edit(rel, [
        ('#if REX_PLATFORM_SWITCH\n#include <opus.h>', '#if REX_PLATFORM_SWITCH || REX_PLATFORM_VITA\n#include <opus.h>'),
        ('#if REX_PLATFORM_SWITCH\n\nstruct Decoder {', '#if REX_PLATFORM_SWITCH || REX_PLATFORM_VITA\n\nstruct Decoder {'),
    ])
# VitaSDK's newlib has machine/endian.h only (no sys/endian.h, which the shared compat header names): the BSD
# byte-order helpers from the compiler's builtins (little-endian ARM).
edit('sdk/switch_compat/endian.h', [
    ('/* newlib keeps the BSD byte-order helpers in sys/endian.h. */\n#include <sys/endian.h>',
     '#if defined(__vita__)\n'
     '/* VitaSDK: machine/endian.h only. Byte-order helpers for a little-endian host. */\n'
     '#include <machine/endian.h>\n#include <stdint.h>\n'
     '#define htobe16(x) __builtin_bswap16((uint16_t)(x))\n#define htobe32(x) __builtin_bswap32((uint32_t)(x))\n'
     '#define htobe64(x) __builtin_bswap64((uint64_t)(x))\n#define be16toh(x) __builtin_bswap16((uint16_t)(x))\n'
     '#define be32toh(x) __builtin_bswap32((uint32_t)(x))\n#define be64toh(x) __builtin_bswap64((uint64_t)(x))\n'
     '#define htole16(x) ((uint16_t)(x))\n#define htole32(x) ((uint32_t)(x))\n#define htole64(x) ((uint64_t)(x))\n'
     '#define le16toh(x) ((uint16_t)(x))\n#define le32toh(x) ((uint32_t)(x))\n#define le64toh(x) ((uint64_t)(x))\n'
     '#else\n'
     '/* newlib keeps the BSD byte-order helpers in sys/endian.h. */\n#include <sys/endian.h>\n#endif'),
])
# newlib has no timegm: vita_libc_supplement.c has one.
edit('sdk/include/rex/filesystem/devices/stfs_xbox.h', [
    ('#if REX_PLATFORM_SWITCH\n// newlib has no timegm; switch_libc_supplement.c provides it.',
     '#if REX_PLATFORM_SWITCH || REX_PLATFORM_VITA\n'
     '// newlib has no timegm; switch_libc_supplement.c provides it (vita_libc_supplement.c on the Vita).'),
])
edit('sdk/thirdparty/renderdoc/renderdoc_app.h', [
    ('#elif defined(__linux__)\n\t#define RENDERDOC_CC\n#else',
     '#elif defined(__linux__) || defined(__vita__)\n\t#define RENDERDOC_CC\n#else'),
])
edit('app/src/me/me_platform_compat.h', [
    ('#else\n#ifndef SIMDE_ENABLE_NATIVE_ALIASES\n#define SIMDE_ENABLE_NATIVE_ALIASES\n#endif\n#include <simde/arm/neon.h>\n#endif',
     '#elif defined(__arm__) && defined(__ARM_NEON)\n'
     '// ARMv7 (the Vita): the real NEON types and ARMv7 intrinsics; SIMDe only adds the AArch64 ones under their\n'
     '// native names (all aliases would redeclare GCC\'s poly64 types).\n'
     '#include <arm_neon.h>\n'
     '#define SIMDE_ARM_NEON_A64V8_ENABLE_NATIVE_ALIASES\n'
     '#include <simde/arm/neon.h>\n'
     '#else\n#ifndef SIMDE_ENABLE_NATIVE_ALIASES\n#define SIMDE_ENABLE_NATIVE_ALIASES\n#endif\n#include <simde/arm/neon.h>\n#endif'),
])
edit('sdk/src/system/mmio_handler.cpp', [
    ('#else\n#error TryDecodeLoadStore not implemented for the target CPU architecture.',
     '#elif REX_ARCH_ARM32\n'
     '  // PS Vita: no ARM32 load/store decoder (yet). An access to an MMIO range is then an unhandled fault,\n'
     '  // reported by exception_handler_vita.cpp. The renderer (Renut) does not go through the GPU registers.\n'
     '  (void)p;\n'
     '  return false;\n'
     '#else\n#error TryDecodeLoadStore not implemented for the target CPU architecture.'),
    ('#else\n#error Register value writing not implemented for the target CPU architecture.',
     '#elif REX_ARCH_ARM32\n    (void)value;  // unreachable: TryDecodeLoadStore fails on ARM32\n'
     '#else\n#error Register value writing not implemented for the target CPU architecture.'),
    ('#else\n#error Register value reading not implemented for the target CPU architecture.',
     '#elif REX_ARCH_ARM32\n      value = 0;  // unreachable: TryDecodeLoadStore fails on ARM32\n'
     '#else\n#error Register value reading not implemented for the target CPU architecture.'),
])

# --- xmemory.cpp: the Vita's compact window ---------------------------------------------------------------------
edit('sdk/src/system/xmemory.cpp', [
    ('#if REX_PLATFORM_LINUX\nuint8_t* MapCompactWindow() {',
     '#if REX_PLATFORM_VITA\n'
     'uint8_t* MapCompactWindow() {\n'
     '  // The Vita (memory_vita.cpp, kubridge): the 46 slots as address space only. Nothing is committed here: the\n'
     '  // heaps commit what the guest allocates, MMIO and the guard slots stay uncommitted and fault. No trap zone\n'
     '  // past the slots (32-bit host); a stray base + guest lands outside the reservation and faults as well.\n'
     '  return static_cast<uint8_t*>(rex::memory::AllocFixed(nullptr, size_t(kWinSlots * kWinSlot),\n'
     '                                                         rex::memory::AllocationType::kReserve,\n'
     '                                                         rex::memory::PageAccess::kNoAccess));\n'
     '}\n'
     '#elif REX_PLATFORM_LINUX\nuint8_t* MapCompactWindow() {'),
    ('  mapping_ = rex::memory::CreateFileMappingHandle(file_name_, mapping_size,\n'
     '                                                  rex::memory::PageAccess::kReadWrite, false);\n'
     '  if (mapping_ == rex::memory::kFileMappingHandleInvalid) {',
     '#if REX_PLATFORM_VITA\n'
     '  // No file mapping on the Vita: the compact window is a kubridge reservation (MapCompactWindow).\n'
     '  (void)mapping_size;\n'
     '  mapping_ = rex::memory::kFileMappingHandleInvalid;\n'
     '  if (false) {\n'
     '#else\n'
     '  mapping_ = rex::memory::CreateFileMappingHandle(file_name_, mapping_size,\n'
     '                                                  rex::memory::PageAccess::kReadWrite, false);\n'
     '  if (mapping_ == rex::memory::kFileMappingHandleInvalid) {\n'
     '#endif'),
    ('  rex_guest_window_compact = REXCVAR_GET(guest_window_compact);\n',
     '#if REX_PLATFORM_VITA\n'
     '  rex_guest_window_compact = true;  // the only layout that fits a 32-bit host\n'
     '#else\n'
     '  rex_guest_window_compact = REXCVAR_GET(guest_window_compact);\n'
     '#endif\n'),
    ('    if (!mapping_base_) {\n      REXSYS_ERROR("Guest window: unable to reserve the compact host range");',
     '    if (!mapping_base_) {\n'
     '#if REX_PLATFORM_VITA\n'
     '      REXSYS_ERROR("Guest window: kubridge could not reserve 736 MB of address space "\n'
     '                   "(kubridge v0.3.1_hotfix in ur0:tai/config.txt under *KERNEL?)");\n'
     '#endif\n'
     '      REXSYS_ERROR("Guest window: unable to reserve the compact host range");'),
])

# --- generated platform files -----------------------------------------------------------------------------------
src = root / 'sdk/src/core/mapped_memory_switch.cpp'
dst = root / 'sdk/src/core/mapped_memory_vita.cpp'
t = src.read_text()
t = t.replace('rex/core/mapped_memory_switch.cpp', 'rex/core/mapped_memory_vita.cpp (generated from mapped_memory_switch.cpp)')
t = t.replace('#if REX_PLATFORM_SWITCH', '#if REX_PLATFORM_VITA').replace('#endif  // REX_PLATFORM_SWITCH', '#endif  // REX_PLATFORM_VITA')
if not dst.exists() or dst.read_text() != t:
    dst.write_text(t)
    print('generated', dst.relative_to(root))
print('done')
