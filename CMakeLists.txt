# frank-nes — NES emulator for RP2350 boards (QuickNES)
# SPDX-License-Identifier: GPL-3.0-or-later
#
# ./build.sh BOARD   (BOARD: M2 M1 Z0 DV OP NA NB FZ FN OL AF PB; FRANK_SDK may point at another frank-sdk)
cmake_minimum_required(VERSION 3.19)

set(FRANK_BOARD "M2" CACHE STRING "Board: M2 M1 Z0 DV OP NA NB FZ FN OL AF PB")
if(NOT FRANK_SDK)
    set(FRANK_SDK ${CMAKE_CURRENT_LIST_DIR}/frank-sdk)
endif()
include(${FRANK_SDK}/cmake/board.cmake)
include(${FRANK_SDK_DIR}/pico_sdk_import.cmake)

project(frank_nes C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
pico_sdk_init()

# every board starts at 252 / 66 / 66 MHz, the safe clocks; the settings move it on (504
# by default) and a start that fails drops back here (src/app/speed.c);
# 378 with the PIO HDMI back-end: its 640x480 line takes 27 us of 31.8 at 252 (37 with
# the CRT look), 18 (25) at 378
if(FRANK_HDMI_BACKEND)
    set(NES_VIDEO_BACKEND ${FRANK_HDMI_BACKEND})
else()
    set(NES_VIDEO_BACKEND ${FRANK_BOARD_VIDEO_BACKEND})
endif()
if(FRANK_VIDEO_OUT STREQUAL "composite")
    # composite is 504 MHz only (frank-sdk docs/gotchas/composite-504-only.md): no other clock
    add_compile_definitions(FRANK_CPU_MHZ=504 FRANK_VREG=VREG_VOLTAGE_1_65 NES_CPU_SAFE=CPU_504 NES_CPU_FIXED=1)
elseif(FRANK_VIDEO_OUT STREQUAL "cvbs")
    # the one-pin composite: a multiple of its sample rate, 501 the nearest to 504
    # (frank-sdk drivers/video/cvbs); set for frank-sdk too, which takes 315 unless told
    set(FRANK_CPU_MHZ 501)
    set(FRANK_VREG VREG_VOLTAGE_1_65)
    add_compile_definitions(NES_CPU_SAFE=CPU_504 NES_CPU_FIXED=1)
elseif(NES_VIDEO_BACKEND STREQUAL "pio" AND NOT FRANK_VIDEO_OUT STREQUAL "vga")
    add_compile_definitions(FRANK_CPU_MHZ=378 FRANK_VREG=VREG_VOLTAGE_1_50 NES_CPU_SAFE=CPU_378)
else()
    add_compile_definitions(FRANK_CPU_MHZ=252 FRANK_VREG=VREG_VOLTAGE_1_10 NES_CPU_SAFE=CPU_252)
endif()
add_compile_definitions(FRANK_PSRAM_MHZ=66 FRANK_FLASH_MHZ=66)

add_subdirectory(${FRANK_SDK_DIR} frank-sdk)

file(READ ${CMAKE_CURRENT_LIST_DIR}/version.txt FW_VERSION)
string(STRIP "${FW_VERSION}" FW_VERSION)

# QuickNES (blargg) and emu2413 (VRC7), from murmnes
file(GLOB QNES_SOURCES ${CMAKE_CURRENT_LIST_DIR}/src/core/quicknes/*.cpp)
set(EMU2413_SOURCES
    src/core/emu2413/emu2413.cpp
    src/core/emu2413/emu2413_state.cpp
)

add_executable(frank_nes
    src/main.c
    src/nes_video.c
    src/nes_audio.c
    src/nes_input.c
    src/palettes.c
    src/palettes_extra.c
    src/alloc.cpp
    src/ui_hal_pico.c
    src/ui/gfx.c
    src/ui/palette.c
    src/ui/fonts.c
    src/ui/pixfont.c
    src/ui/theme.c
    src/ui/ui_core.c
    src/ui/art.c
    src/ui/browser_view.c
    src/ui/browser.c
    src/ui/settings_ui.c
    src/ui/padview.c
    src/ui/padart.c
    src/ui/ingame.c
    src/ui/welcome.c
    src/app/settings.c
    src/app/speed.c
    src/app/settings_io.c
    src/app/romdb.c
    ${QNES_SOURCES}
    ${EMU2413_SOURCES}
)
target_include_directories(frank_nes PRIVATE
    src
    src/ui
    src/core/quicknes
    src/core/emu2413
)
target_compile_definitions(frank_nes PRIVATE
    FW_NAME="frank-nes" FW_VERSION="${FW_VERSION}"
    NDEBUG
    NO_UNALIGNED_ACCESS
    QNES_EXT_TILE_CACHE
    PICO_CXX_DISABLE_ALLOCATION_OVERRIDES=1   # src/alloc.cpp has them
)
# the core as murmnes built it
set_source_files_properties(${QNES_SOURCES} ${EMU2413_SOURCES} PROPERTIES COMPILE_OPTIONS
    "-O2;-mno-unaligned-access;-fno-exceptions;-fno-rtti;-Wno-sign-compare;-Wno-unused-parameter")
# bench variants: cmake -DNES_DEFS="NAME=1;OTHER=2"
set(NES_DEFS "" CACHE STRING "Extra compile definitions (bench variants)")
if(NES_DEFS)
    target_compile_definitions(frank_nes PRIVATE ${NES_DEFS})
endif()
target_link_libraries(frank_nes frank_video frank_audio frank_input frank_storage)
frank_firmware(frank_nes NAME frank-nes)
