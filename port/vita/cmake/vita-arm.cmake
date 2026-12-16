# PS Vita cross toolchain for VitaSDK (GCC 15, newlib, arm-vita-eabi).
#
# Modelled on tools/switch/cmake/switch-devkitA64.cmake: this file only picks the compiler and flags; the SDK's
# own CMake handles the Vita once REXGLUE_PLATFORM_VITA is set (static runtime, SDL3 from VitaSDK, no Vulkan driver,
# VPK packaging in sdk/cmake/rexglue_vita.cmake).
#
# Usage:
#   cmake -G Ninja -DCMAKE_TOOLCHAIN_FILE=<this file> -S app -B out/vita
#
# Flags:
#   -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard  the Vita's CPU (4x Cortex-A9, NEON, VFPv3-D32)
#   -mthumb                                      Thumb-2: ~25% smaller code than ARM for the same speed on A9
#                                                (measured on the generated code, OPTIMIZATIONS.md "Vita build")
#   -ffp-contract=off                            no fused multiply-add: the PPC results stay bit exact (rules)
#   -D_GNU_SOURCE                                newlib's POSIX/GNU declarations (strdup, posix_memalign, strtok_r,
#                                                timegm), as the Switch build does
#   -DVK_USE_64_BIT_PTR_DEFINES=1                Vulkan handles as pointers: the Vita links no Vulkan driver, the
#                                                xenia Vulkan code only has to compile (as the Switch without NVK)

if(NOT DEFINED ENV{VITASDK} AND NOT DEFINED VITASDK)
    if(EXISTS "$ENV{HOME}/vitasdk")
        set(ENV{VITASDK} "$ENV{HOME}/vitasdk")
    endif()
endif()
include("$ENV{VITASDK}/share/vita.toolchain.cmake")

set(REXGLUE_PLATFORM_VITA ON CACHE BOOL "Build rexglue for PS Vita (VitaSDK)")
set(REXGLUE_ENABLE_TRACY OFF CACHE BOOL "Tracy is unavailable on the Vita" FORCE)
set(REXGLUE_ENABLE_PERF_COUNTERS OFF CACHE BOOL "No perf counters on the Vita" FORCE)
set(REXGLUE_USE_VULKAN ON CACHE BOOL "Vulkan code compiled, no driver linked" FORCE)
set(REXGLUE_USE_D3D12 OFF CACHE BOOL "No D3D12 on the Vita" FORCE)
set(CMAKE_TRY_COMPILE_TARGET_TYPE STATIC_LIBRARY)

set(_VITA_ARCH_FLAGS "-mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard -mthumb -ffp-contract=off -D_GNU_SOURCE -DVK_USE_64_BIT_PTR_DEFINES=1 -DVULKAN_HPP_ENABLE_DYNAMIC_LOADER_TOOL=0 -DSPDLOG_NO_TZ_OFFSET")
# Normal variables, not cache entries: vita.toolchain.cmake already binds CMAKE_C(XX)_FLAGS as normal variables
# (with -Wl,-q), which would hide a cache entry.
string(FIND "${CMAKE_CXX_FLAGS}" "-mcpu=cortex-a9" _vita_flags_set)
if(_vita_flags_set EQUAL -1)
    # GCC 14 made three old C diagnostics errors; FFmpeg's C (libavutil/opt.c) trips the first. Warnings again.
    set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -ffunction-sections -fdata-sections ${_VITA_ARCH_FLAGS} -Wno-psabi -Wno-error=incompatible-pointer-types -Wno-error=int-conversion -Wno-error=implicit-function-declaration")
    set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -ffunction-sections -fdata-sections ${_VITA_ARCH_FLAGS} -Wno-psabi")
    set(CMAKE_ASM_FLAGS "${CMAKE_ASM_FLAGS} -mcpu=cortex-a9 -mfpu=neon -mfloat-abi=hard")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -Wl,--gc-sections")
endif()
set(CMAKE_DL_LIBS "")
# The last libraries on every link line: static archives listed earlier (FFmpeg, glslang, the runtime) call pthread,
# and GCC adds libstdc++ only after the user libraries, so a -lpthread earlier on the line leaves symbols unresolved.
set(CMAKE_C_STANDARD_LIBRARIES "-lpthread")
set(CMAKE_CXX_STANDARD_LIBRARIES "-lpthread")
set(CMAKE_POSITION_INDEPENDENT_CODE OFF)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
