# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.2.0)
set(toolchainVersion 14_2_Rel1)
set(picotoolVersion 2.2.0-a4)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
cmake_minimum_required(VERSION 3.13)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# --- Board: Pico Held 2 (RP2350B), see boards/picoheld_2.h ---
list(APPEND PICO_BOARD_HEADER_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/boards)
set(PICO_PLATFORM rp2350)
set(PICO_BOARD picoheld_2 CACHE STRING "Board type")

# 0 = Pico Held 2 v1.5 (SunmaxIC panel), 1 = v1.4 (Buydisplay panel)
set(PICOHELD2_HW_VARIANT 0 CACHE STRING "Pico Held 2 hardware variant (0 = v1.5 SunmaxIC, 1 = v1.4 Buydisplay)")
set_property(CACHE PICOHELD2_HW_VARIANT PROPERTY STRINGS 0 1)

# System clock in kHz (252000 = exact 252 MHz PLL setting; e.g. 300000 for a
# faster LCD refresh - the DPI scanout is DMA bound and scales with clk_sys)
set(HELD_SYS_CLOCK_KHZ 300000 CACHE STRING "System clock in kHz")

include(pico_sdk_import.cmake)

project(wili8jam C CXX ASM)

pico_sdk_init()

# Board variant is visible to every target (board header + Pico Engine hwcfg.h)
add_compile_definitions(
    PICOHELD2_HW_VARIANT=${PICOHELD2_HW_VARIANT}
    PE_CONFIG_NO=${PICOHELD2_HW_VARIANT}
    HELD_SYS_CLOCK_KHZ=${HELD_SYS_CLOCK_KHZ}
)

# --- Lua 5.4.7 static library ---
set(LUA_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/lua-5.4.7/src)

file(GLOB LUA_CORE_SOURCES ${LUA_SRC_DIR}/*.c)
# Remove standalone program mains
list(REMOVE_ITEM LUA_CORE_SOURCES
    ${LUA_SRC_DIR}/lua.c
    ${LUA_SRC_DIR}/luac.c
)

add_library(lua54 STATIC ${LUA_CORE_SOURCES})

target_include_directories(lua54 PUBLIC ${LUA_SRC_DIR})

# luaconf overrides for embedded use (luaconf.h has #ifndef guards for these)
target_compile_definitions(lua54 PUBLIC
    LUA_32BITS=1
    LUAI_MAXSTACK=2000
)
target_compile_definitions(lua54 PRIVATE
    LUA_USE_C89
)

# Ensure Lua is built as C
set_target_properties(lua54 PROPERTIES LINKER_LANGUAGE C)

# --- TLSF allocator (vendored) ---
add_library(tlsf STATIC tlsf/tlsf.c)
target_include_directories(tlsf PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# --- FatFS library (SD card) ---
add_library(fatfs STATIC
    fatfs/ff.c
    fatfs/ffunicode.c
    fatfs/ffsystem.c
    fatfs/diskio.c
)
target_include_directories(fatfs PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/fatfs
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(fatfs PUBLIC pico_stdlib hardware_spi)

# --- Pico Engine hardware drivers (picoengine/, used unmodified) ---
# Only the parts wili8jam needs: DPI LCD, backlight, buttons, power.
# (picoengine/CMakeLists.txt is not used: it pulls in a 2nd FatFS and the MCU LCD drivers.)
set(PE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/picoengine/src)

add_library(picoengine_hw STATIC
    ${PE_DIR}/hardware/lcd/lcd_dpi/lcd_dpi.cpp
    ${PE_DIR}/hardware/lcd/backlight/backlight.cpp
    ${PE_DIR}/hardware/controls/controls.cpp
    ${PE_DIR}/hardware/power/power.cpp
)
target_include_directories(picoengine_hw PUBLIC
    ${PE_DIR}
    ${PE_DIR}/fonts
    ${PE_DIR}/graphics
    ${PE_DIR}/hardware
    ${PE_DIR}/hardware/lcd
    ${PE_DIR}/hardware/controls
    ${PE_DIR}/utils
)
foreach(PIO_SRC
        lcd_dpi_pio_scanout_3x
        lcd_dpi_pio_scanout_2x
        lcd_dpi_pio_addr_dec
        lcd_dpi_pio_addr_dec_8bit
        lcd_dpi_pio_clut)
    pico_generate_pio_header(picoengine_hw ${PE_DIR}/hardware/lcd/lcd_dpi/${PIO_SRC}.pio)
endforeach()
target_compile_options(picoengine_hw PRIVATE -O3)
target_link_libraries(picoengine_hw PUBLIC
    pico_stdlib
    pico_multicore
    hardware_adc
    hardware_dma
    hardware_pio
    hardware_pwm
    hardware_clocks
    hardware_resets
    hardware_sync
)

# --- Main executable ---
add_executable(wili8jam
    src/main.cpp
    src/held_hw.cpp
    src/held_prof.c
    src/lua_pin.c
    src/savestate.c
    src/settings.c
    src/syscalls.c
    src/sysmenu.c
    src/sdcard.c
    src/gfx.c
    src/input.c
    src/audio.c
    src/p8_preprocess.c
    src/p8_api.c
    src/p8_sfx.c
    src/p8_cart.c
    src/p8_png.c
    src/p8_console.c
)

# Generate PIO header for I2S audio
pico_generate_pio_header(wili8jam ${CMAKE_CURRENT_SOURCE_DIR}/src/audio_i2s.pio)

target_include_directories(wili8jam PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${LUA_SRC_DIR}
)

# Pico Held 2 launcher support (power latch before main(), back to launcher,
# shared /config/settings.ini), vendored from picoheld2_flash_launcher_rp2350
add_subdirectory(third_party/ph2_app_support ph2_app_support)

target_link_libraries(wili8jam PRIVATE
    ph2_app_support
    ph2_settings
    lua54
    tlsf
    fatfs
    picoengine_hw
    pico_stdlib
    hardware_pio
    hardware_spi
    hardware_sync
    hardware_dma
    hardware_clocks
    hardware_watchdog
)

# Increase stack size — default 0x800 (2KB) is too small for Lua + FatFS
# Lua call chain can be deep; FIL structs now static to save stack space
target_compile_definitions(wili8jam PRIVATE PICO_STACK_SIZE=0x1000)

# USB CDC serial for debug output + REPL (no UART: its pins are shared with the SD card)
pico_enable_stdio_usb(wili8jam 1)
pico_enable_stdio_uart(wili8jam 0)

pico_add_extra_outputs(wili8jam)

# Show the flash/RAM usage summary after linking
target_link_options(wili8jam PRIVATE "LINKER:--print-memory-usage")

# --- Hot code in RAM ---
# Code runs from flash through the 16 KB XIP cache, which it shares with the
# PSRAM (Lua heap). The Lua VM core, the allocator and the PICO-8 drawing
# code are linked into the RAM-resident .data section instead (~100 KB).
# The files are added to the EXCLUDE_FILE list of flash .text in the SDK's
# linker script, which then places all excluded .text in .data (RAM) by itself.
# SDK >= 2.3 keeps that list in an include file which can be overridden; for
# older SDKs a patched copy of memmap_default.ld is generated.
option(HELD_HOT_CODE_IN_RAM "Link the Lua VM core and PICO-8 drawing code into RAM" ON)
if(HELD_HOT_CODE_IN_RAM)
    set(HOT_OBJS
        "*liblua54.a:lvm.c.o *liblua54.a:ltable.c.o *liblua54.a:lgc.c.o"
        "*liblua54.a:ldo.c.o *liblua54.a:lfunc.c.o *liblua54.a:lstring.c.o"
        "*liblua54.a:ltm.c.o *liblua54.a:lapi.c.o *liblua54.a:lauxlib.c.o"
        "*liblua54.a:lobject.c.o *libtlsf.a:tlsf.c.o *lua_pin.c.o"
        "*gfx.c.o *p8_api.c.o *held_hw.cpp.o *libpicoengine_hw.a:lcd_dpi.cpp.o"
        "*double_aeabi_dcp.S.o *double_conv_m33.S.o")
    string(JOIN " " HOT_OBJS ${HOT_OBJS})
    set(SDK_LD ${PICO_SDK_PATH}/src/rp2_common/pico_standard_link/script_include/default_text_excludes.incl)
    if(EXISTS ${SDK_LD})
        set(LD_OVERRIDE ON)
        set(LD_LIST "*(EXCLUDE_FILE(*libgcc.a: *libm.a:")
    else()
        set(LD_OVERRIDE OFF)
        set(SDK_LD ${PICO_SDK_PATH}/src/rp2_common/pico_crt0/rp2350/memmap_default.ld)
        set(LD_LIST "*(EXCLUDE_FILE(*libgcc.a: *libc.a:*lib_a-mem*.o *libm.a:")
    endif()
    file(READ ${SDK_LD} LD_TEXT)
    set(LD_FROM "${LD_LIST}) .text*)")
    set(LD_TO   "${LD_LIST} ${HOT_OBJS}) .text*)")
    string(FIND "${LD_TEXT}" "${LD_FROM}" LD_POS)
    if(LD_POS EQUAL -1)
        message(FATAL_ERROR "HELD_HOT_CODE_IN_RAM: pattern not found in ${SDK_LD} (SDK changed?)")
    endif()
    string(REPLACE "${LD_FROM}" "${LD_TO}" LD_TEXT "${LD_TEXT}")
    if(LD_OVERRIDE)
        set(LD_DIR ${CMAKE_BINARY_DIR}/linker_override)
        file(WRITE ${LD_DIR}/default_text_excludes.incl "${LD_TEXT}")
        pico_add_linker_script_override_path(wili8jam ${LD_DIR} FILES default_text_excludes.incl)
    else()
        # pico_flash_region.ld (INCLUDEd by the script) is generated in CMAKE_BINARY_DIR
        file(WRITE ${CMAKE_BINARY_DIR}/memmap_wili8jam.ld "${LD_TEXT}")
        pico_set_linker_script(wili8jam ${CMAKE_BINARY_DIR}/memmap_wili8jam.ld)
    endif()
    target_compile_definitions(wili8jam PRIVATE HELD_HOT_CODE_IN_RAM=1)
endif()

# --- Hardware bring-up test (display, colours, scaling, buttons, audio) ---
# Not built by default; for bringing up new hardware: -DPICOHELD2_BUILD_HWTEST=ON
option(PICOHELD2_BUILD_HWTEST "Build the picoheld2_hwtest bring-up firmware" OFF)
if (PICOHELD2_BUILD_HWTEST)
add_executable(picoheld2_hwtest
    src/hwtest.c
    src/held_hw.cpp
    src/held_prof.c
    src/gfx.c
    src/input.c
    src/audio.c
    src/p8_sfx.c
)
pico_generate_pio_header(picoheld2_hwtest ${CMAKE_CURRENT_SOURCE_DIR}/src/audio_i2s.pio)
target_include_directories(picoheld2_hwtest PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${LUA_SRC_DIR}
)
target_link_libraries(picoheld2_hwtest PRIVATE
    ph2_app_support
    lua54
    picoengine_hw
    pico_stdlib
    hardware_pio
    hardware_dma
    hardware_clocks
    hardware_watchdog
)
pico_enable_stdio_usb(picoheld2_hwtest 1)
pico_enable_stdio_uart(picoheld2_hwtest 0)
pico_add_extra_outputs(picoheld2_hwtest)
endif()
