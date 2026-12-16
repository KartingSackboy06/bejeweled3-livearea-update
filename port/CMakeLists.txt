# Bejeweled 3 Vita port: milestone 0 skeleton (toolchain + packaging proof). No game code yet.
cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{VITASDK})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define VITASDK to point to your SDK path!")
  endif()
endif()

project(bejeweled3 C CXX)
include("${VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_APP_NAME "Bejeweled 3")
set(VITA_TITLEID  "BJWL00003")
set(VITA_VERSION  "00.01")

set(CMAKE_C_FLAGS   "${CMAKE_C_FLAGS} -std=gnu11 -g -Wall -fsigned-char")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -std=gnu++17 -g -Wall -fsigned-char")
set(CMAKE_C_FLAGS_RELEASE   "-O3 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O3 -DNDEBUG")

# 365 MiB main budget: the 360 game was written for 512 MiB, so it will need every byte.
set(VITA_MKSFOEX_FLAGS "${VITA_MKSFOEX_FLAGS} -d ATTRIBUTE2=12")

add_executable(${PROJECT_NAME}
  src/main.c
  vita/vita_runtime.c
)

find_package(SDL2 REQUIRED)
target_link_libraries(${PROJECT_NAME}
  SDL2::SDL2
  SceDisplay_stub SceCtrl_stub SceTouch_stub SceMotion_stub
  SceAudio_stub SceGxm_stub ScePower_stub SceAppUtil_stub SceCommonDialog_stub
  -pthread
)

vita_create_self(${PROJECT_NAME}.self ${PROJECT_NAME})
vita_create_vpk(${PROJECT_NAME}.vpk ${VITA_TITLEID} ${PROJECT_NAME}.self
  VERSION ${VITA_VERSION}
  NAME ${VITA_APP_NAME}
  FILE sce_sys/icon0.png sce_sys/icon0.png
  FILE sce_sys/livearea/contents/bg.png sce_sys/livearea/contents/bg.png
  FILE sce_sys/livearea/contents/startup.png sce_sys/livearea/contents/startup.png
  FILE sce_sys/livearea/contents/template.xml sce_sys/livearea/contents/template.xml
  # Never add game files here: users copy their own to ux0:data/bejeweled3/.
)
