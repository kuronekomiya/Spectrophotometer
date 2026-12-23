# Juice spectrophotometer firmware - Raspberry Pi Pico (RP2040), Pico SDK (VS Code Raspberry Pi Pico extension)
cmake_minimum_required(VERSION 3.13)
set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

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
set(PICO_BOARD pico CACHE STRING "Board type")      # Pico 1 (RP2040)

include(pico_sdk_import.cmake)
project(juice_spectro C CXX ASM)
pico_sdk_init()

# ---- Main program: VS Code "Run Project" flashes THIS target (the first one).
# The full state machine (src/): init -> idle -> get_measurement / calibrate ...
file(GLOB_RECURSE SPECTRO_SRC CONFIGURE_DEPENDS ${CMAKE_CURRENT_LIST_DIR}/src/*.c)
# FatFs R0.16 (ChaN, lib/fatfs) for the SD card: FAT32 files LOG.CSV and CALnnnn.CSV
set(FATFS_DIR ${CMAKE_CURRENT_LIST_DIR}/lib/fatfs)
add_executable(juice_spectro ${SPECTRO_SRC} ${FATFS_DIR}/ff.c)
target_include_directories(juice_spectro PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src ${FATFS_DIR})
target_compile_options(juice_spectro PRIVATE -Wall -Wextra -Wno-unused-parameter)
set_source_files_properties(${FATFS_DIR}/ff.c PROPERTIES COMPILE_OPTIONS "-w")   # third-party: no warnings
pico_set_program_name(juice_spectro "juice_spectro")
pico_set_program_version(juice_spectro "3.1")
pico_enable_stdio_usb(juice_spectro 1)
pico_enable_stdio_uart(juice_spectro 0)
target_link_libraries(juice_spectro pico_stdlib hardware_i2c hardware_spi hardware_flash hardware_sync hardware_pwm)
pico_add_extra_outputs(juice_spectro)

# ---- Step-by-step hardware tests (each builds its own .uf2 in build/) ----
add_executable(step1_hello tests/step1_hello.c)
pico_enable_stdio_usb(step1_hello 1)
pico_enable_stdio_uart(step1_hello 0)
target_link_libraries(step1_hello pico_stdlib)
pico_add_extra_outputs(step1_hello)

add_executable(step2_sensor tests/step2_sensor.c)
pico_enable_stdio_usb(step2_sensor 1)
pico_enable_stdio_uart(step2_sensor 0)
target_link_libraries(step2_sensor pico_stdlib hardware_i2c)
pico_add_extra_outputs(step2_sensor)

add_executable(step3_lamp tests/step3_lamp.c)
pico_enable_stdio_usb(step3_lamp 1)
pico_enable_stdio_uart(step3_lamp 0)
target_link_libraries(step3_lamp pico_stdlib hardware_i2c)
pico_add_extra_outputs(step3_lamp)

# colour OLED (SSD1331) on SPI1: uses the main program's screen driver
add_executable(step4_oled tests/step4_oled.c src/drivers/ssd1331.c src/drivers/spi_bus.c)
target_include_directories(step4_oled PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)
pico_enable_stdio_usb(step4_oled 1)
pico_enable_stdio_uart(step4_oled 0)
target_link_libraries(step4_oled pico_stdlib hardware_spi)
pico_add_extra_outputs(step4_oled)

add_executable(step5_buttons tests/step5_buttons.c)
pico_enable_stdio_usb(step5_buttons 1)
pico_enable_stdio_uart(step5_buttons 0)
target_link_libraries(step5_buttons pico_stdlib)
pico_add_extra_outputs(step5_buttons)

# (step 6, the RGB status LED, was removed: the LED is no longer fitted)

add_executable(step7_sd tests/step7_sd.c)
pico_enable_stdio_usb(step7_sd 1)
pico_enable_stdio_uart(step7_sd 0)
target_link_libraries(step7_sd pico_stdlib hardware_spi)
pico_add_extra_outputs(step7_sd)

# final hardware check (and simple Blank / Sample measurement)
add_executable(step8_final_check tests/step8_final_check.c
               src/drivers/ssd1331.c src/drivers/spi_bus.c src/drivers/sd_spi.c)
target_include_directories(step8_final_check PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)
pico_enable_stdio_usb(step8_final_check 1)
pico_enable_stdio_uart(step8_final_check 0)
target_link_libraries(step8_final_check pico_stdlib hardware_i2c hardware_spi)
pico_add_extra_outputs(step8_final_check)


# Step 9: diagnostic for the AS7343 sensor and the SD card (Serial Monitor report)
add_executable(step9_diag tests/step9_diag.c)
pico_enable_stdio_usb(step9_diag 1)
pico_enable_stdio_uart(step9_diag 0)
target_link_libraries(step9_diag pico_stdlib hardware_i2c hardware_spi)
pico_add_extra_outputs(step9_diag)

# Step 10: lamp only (GP0). 10 s on, then 2 s on / 2 s off; type 1 / 0 / b in the Serial Monitor
add_executable(step10_lamp_gp0 tests/step10_lamp_gp0.c)
pico_enable_stdio_usb(step10_lamp_gp0 1)
pico_enable_stdio_uart(step10_lamp_gp0 0)
target_link_libraries(step10_lamp_gp0 pico_stdlib)
pico_add_extra_outputs(step10_lamp_gp0)

# DEMO for filming: mock "apple juice 30 %, confidence 65 %" result (not a measurement)
add_executable(demo_apple tests/demo_apple.c src/drivers/ssd1331.c src/drivers/spi_bus.c)
target_include_directories(demo_apple PRIVATE ${CMAKE_CURRENT_LIST_DIR}/src)
pico_enable_stdio_usb(demo_apple 1)
pico_enable_stdio_uart(demo_apple 0)
target_link_libraries(demo_apple pico_stdlib hardware_spi)
pico_add_extra_outputs(demo_apple)
