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
cmake_minimum_required(VERSION 3.13)

# Alvo: Raspberry Pi Pico 2 (RP2350, núcleos Arm). Pico SDK 2.x.
set(PICO_BOARD pico2 CACHE STRING "Placa")
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(pico_sdk_import.cmake)
project(tracao_fw C CXX ASM)
pico_sdk_init()

include(cmake/version.cmake)

# USB serial (v0.6.2): o SDK 2.3.1 traz só 64 bytes de FIFO de saída do CDC e espera até 500 ms pelo PC a cada
# escrita. Com um leitor lento a Pico ficava presa no printf (laço de 1 ms parado) e cortava linhas. Agora: FIFO de
# 2 KB (~20 linhas), espera máxima de 2 ms, e o hal_log só escreve uma linha se ela couber inteira (senão descarta e
# conta: campo "txdrop" do "st"). Vale para todos os alvos (o TinyUSB é compilado dentro deles).
add_compile_definitions(CFG_TUD_CDC_TX_BUFSIZE=2048 PICO_STDIO_USB_STDOUT_TIMEOUT_US=2000)

add_subdirectory(src/services)
add_subdirectory(src/app)
add_subdirectory(src/drivers_pico2)

add_executable(tracao_fw src/main.c)
target_include_directories(tracao_fw PRIVATE
    ${CMAKE_BINARY_DIR}/generated
    src/hal src/board src/config)
target_link_libraries(tracao_fw PRIVATE fw_app fw_services fw_drivers_pico2)
target_compile_options(tracao_fw PRIVATE -Wall -Wextra)

pico_enable_stdio_usb(tracao_fw 1)    # log por USB (CDC); UART0 fica para o Modbus
pico_enable_stdio_uart(tracao_fw 0)
pico_add_extra_outputs(tracao_fw)
