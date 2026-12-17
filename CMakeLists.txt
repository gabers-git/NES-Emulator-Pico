cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD pico2 CACHE STRING "Pico board")
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(nes_pico C CXX ASM)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

pico_sdk_init()

set(NES_ROM "${CMAKE_CURRENT_SOURCE_DIR}/roms/game.nes" CACHE FILEPATH
    "Optional iNES ROM to embed in the firmware")
set(NES_SYS_CLOCK_KHZ "150000" CACHE STRING "RP2350 system clock in kHz")
option(NES_ENABLE_ASYNC_RENDERING "Render PPU scanlines on core 1" ON)
option(NES_USE_PIO_DISPLAY "Stream display pixels with PIO" ON)

set(ROM_SOURCE src/rom_data.cpp)
if(EXISTS "${NES_ROM}")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(ROM_HEADER "${CMAKE_CURRENT_BINARY_DIR}/generated/rom_data.generated.hpp")
    add_custom_command(
        OUTPUT "${ROM_HEADER}"
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/generated"
        COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/tools/embed_rom.py"
                "${NES_ROM}" "${ROM_HEADER}"
        DEPENDS "${NES_ROM}" tools/embed_rom.py
        VERBATIM
    )
    add_custom_target(embed_rom DEPENDS "${ROM_HEADER}")
endif()

add_executable(nes_pico
    src/main.cpp
    src/cpu6502.cpp
    src/ppu.cpp
    src/nes.cpp
    src/display.cpp
    src/cartridge.cpp
    ${ROM_SOURCE}
)
pico_generate_pio_header(nes_pico ${CMAKE_CURRENT_LIST_DIR}/src/display.pio)

target_include_directories(nes_pico PRIVATE src)
target_compile_definitions(nes_pico PRIVATE NES_SYS_CLOCK_KHZ=${NES_SYS_CLOCK_KHZ})
if(NES_ENABLE_ASYNC_RENDERING)
    target_compile_definitions(nes_pico PRIVATE NES_ENABLE_ASYNC_RENDERING=1)
endif()
if(NES_USE_PIO_DISPLAY)
    target_compile_definitions(nes_pico PRIVATE NES_USE_PIO_DISPLAY=1)
endif()
set_source_files_properties(src/cpu6502.cpp src/nes.cpp src/ppu.cpp src/display.cpp PROPERTIES COMPILE_OPTIONS -flto)
target_link_options(nes_pico PRIVATE -flto)
if(EXISTS "${NES_ROM}")
    add_dependencies(nes_pico embed_rom)
    target_include_directories(nes_pico PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
endif()

target_link_libraries(nes_pico
    pico_stdlib
    hardware_dma
    hardware_pio
    hardware_spi
    pico_multicore
)

pico_enable_stdio_usb(nes_pico 1)