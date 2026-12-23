# Stand-alone Pico 2 (RP2350) light test: lamp on GP0 + test LED on GP14.
# Separate from the main project, which is built for the Pico 1 (RP2040).
# VS Code Pico extension: File > Open Folder on THIS folder, then Run / Compile.
cmake_minimum_required(VERSION 3.13)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)

# == DO NOT EDIT THE FOLLOWING LINES for the Raspberry Pi Pico VS Code Extension to work ==
if(WIN32)
    set(USERHOME $ENV{USERPROFILE})
else()
    set(USERHOME $ENV{HOME})
endif()
set(sdkVersion 2.3.1)
set(toolchainVersion 15_2_Rel1)
set(picotoolVersion 2.3.1)
set(picoVscode ${USERHOME}/.pico-sdk/cmake/pico-vscode.cmake)
if (EXISTS ${picoVscode})
    include(${picoVscode})
endif()
# ====================================================================================
set(PICO_BOARD pico2 CACHE STRING "Board type")     # Pico 2 (RP2350)

include(pico_sdk_import.cmake)
project(step11_lamp_led_pico2 C CXX ASM)
pico_sdk_init()

add_executable(step11_lamp_led_pico2 step11_lamp_led_pico2.c)
pico_enable_stdio_usb(step11_lamp_led_pico2 1)
pico_enable_stdio_uart(step11_lamp_led_pico2 0)
target_link_libraries(step11_lamp_led_pico2 pico_stdlib)
pico_add_extra_outputs(step11_lamp_led_pico2)
