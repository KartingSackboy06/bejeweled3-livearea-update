#==========================================================
# rexglue_vita.cmake - PS Vita (VitaSDK)
#
#   rexglue_vita_configure_target(<target> [GPU_PLUGINS ...])
#       what rexglue_configure_target does on the Vita
#   rexglue_vita_add_vpk(<target> TITLE_ID <9 chars> NAME <..> [VERSION <XX.YY>] [SCE_SYS <dir>])
#       eboot.bin, param.sfo and <target>.vpk next to the executable
#
# Requires tools/vita/cmake/vita-arm.cmake (VitaSDK's toolchain plus the port's flags). Modelled on
# rexglue_switch.cmake: one static executable, the runtime and the GPU plugin linked whole.
#==========================================================
include_guard(GLOBAL)

include("${VITASDK}/share/vita.cmake" REQUIRED)

# Memory: ATTRIBUTE2=12 in the SFO raises the process budget to 365 MB (skill runtime.md section 2); the newlib heap
# size is set by the title (sceLibcHeapSize / _newlib_heap_size_user) in its own startup file.
set(REXGLUE_VITA_SFO_ATTRIBUTE2 "12" CACHE STRING "param.sfo ATTRIBUTE2 (12 = 365 MB of main memory)")

function(rexglue_vita_configure_target target_name)
    cmake_parse_arguments(ARG "" "" "GPU_PLUGINS" ${ARGN})

    # SDL3 gives the window, events, gamepad and audio, as on the PC.
    target_sources(${target_name} PRIVATE
        ${REXGLUE_SHARE_DIR}/windowed_app_main_sdl.cpp
        ${REXGLUE_SHARE_DIR}/rex_app.cpp
        # heap / stack sizes and clocks (port/vita/core/vita_runtime.c): an object of the eboot, not of an archive
        ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/core/vita_runtime.c
        # achievements as trophies (pack built on the device from the game's XDBF; NoTrpDrm): trophies_vita.cpp
        ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../src/core/trophies_vita.cpp)
    target_compile_definitions(${target_name} PRIVATE REXGLUE_BUILD_CONFIG="$<CONFIG>")
    target_compile_features(${target_name} PRIVATE cxx_std_23)

    # Every object of the runtime and of the GPU plugin goes into the eboot (static constructors register cvars,
    # kernel exports and the plugin entry point; from an archive the linker would drop them).
    set(_whole "$<TARGET_FILE:rexruntime>")
    set(_libs rexruntime)
    foreach(_plugin IN LISTS ARG_GPU_PLUGINS)
        if(NOT TARGET rexgpu-${_plugin})
            message(FATAL_ERROR "rexglue_vita_configure_target: unknown GPU plugin '${_plugin}'")
        endif()
        list(APPEND _whole "$<TARGET_FILE:rexgpu-${_plugin}>")
        list(APPEND _libs rexgpu-${_plugin})
    endforeach()
    string(JOIN "," _whole_csv ${_whole})
    target_link_options(${target_name} PRIVATE "LINKER:--whole-archive,${_whole_csv},--no-whole-archive")
    # Large host allocations are recorded (vita_runtime.c, __wrap_malloc and co.): what fills the newlib heap.
    # vita-elf-create appends its SCE data after the text segment; the data segment is 64 KiB aligned, so without
    # headroom a link whose text happens to end just below a 64 KiB boundary fails ("segment 1 overlaps").
    target_link_options(${target_name} PRIVATE "LINKER:--defsym=__sce_headroom=0x2000")
    target_link_options(${target_name} PRIVATE "LINKER:--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=memalign,--wrap=posix_memalign,--wrap=free,--wrap=_Znwj,--wrap=_Znaj,--wrap=sceKernelCreateThread")
    set_property(TARGET ${target_name} APPEND PROPERTY LINK_DEPENDS ${_whole})
    target_link_libraries(${target_name} PRIVATE ${_libs})

    # kubridge (user stub) for memory reserve/commit and the exception handler; the system modules SDL3 and the
    # renderer use.
    target_link_libraries(${target_name} PRIVATE
        SDL3::SDL3
        kubridge_stub
        SceGxm_stub SceDisplay_stub SceCtrl_stub SceTouch_stub SceMotion_stub SceHid_stub
        SceAudio_stub SceAudioIn_stub SceAppMgr_stub SceAppUtil_stub SceCommonDialog_stub SceSysmodule_stub
        SceKernelDmacMgr_stub SceIme_stub ScePower_stub SceShaccCg_stub SceShaccCgExt taihen_stub
        SceNpTrophy_stub z pthread m stdc++)

    if(TARGET imgui)
        target_include_directories(${target_name} PRIVATE $<TARGET_PROPERTY:imgui,INTERFACE_INCLUDE_DIRECTORIES>)
    endif()
endfunction()

function(rexglue_vita_add_vpk target_name)
    cmake_parse_arguments(ARG "" "TITLE_ID;NAME;VERSION;SCE_SYS" "" ${ARGN})
    if(NOT ARG_TITLE_ID OR NOT ARG_NAME)
        message(FATAL_ERROR "rexglue_vita_add_vpk: TITLE_ID and NAME are required")
    endif()
    string(LENGTH "${ARG_TITLE_ID}" _len)
    if(NOT _len EQUAL 9)
        message(FATAL_ERROR "rexglue_vita_add_vpk: TITLE_ID must be exactly 9 characters (got '${ARG_TITLE_ID}')")
    endif()
    if(NOT ARG_VERSION)
        set(ARG_VERSION "01.00")
    endif()
    vita_create_self(eboot.bin ${target_name} UNSAFE)
    set(_files)
    if(ARG_SCE_SYS)
        foreach(_f icon0.png livearea/contents/bg.png livearea/contents/startup.png livearea/contents/template.xml)
            if(EXISTS "${ARG_SCE_SYS}/${_f}")
                list(APPEND _files FILE "${ARG_SCE_SYS}/${_f}" "sce_sys/${_f}")
            endif()
        endforeach()
    endif()
    # vita_create_vpk passes VITA_MKSFOEX_FLAGS to vita-mksfoex (VitaSDK's vita.cmake).
    set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=${REXGLUE_VITA_SFO_ATTRIBUTE2}")
    vita_create_vpk(${target_name}.vpk ${ARG_TITLE_ID} eboot.bin
        VERSION ${ARG_VERSION}
        NAME "${ARG_NAME}"
        ${_files})
endfunction()
