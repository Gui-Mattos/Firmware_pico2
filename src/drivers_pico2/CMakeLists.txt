# Drivers da Pico 2 (L1): únicos arquivos que incluem cabeçalhos do Pico SDK.
add_library(fw_drivers_pico2 STATIC
    time_pico.c
    led_pico.c
    log_pico.c
    chip_info.c
)
target_include_directories(fw_drivers_pico2 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../hal
    ${CMAKE_CURRENT_SOURCE_DIR}/../board
    ${CMAKE_CURRENT_SOURCE_DIR}/../config)
target_link_libraries(fw_drivers_pico2 PUBLIC pico_stdlib hardware_gpio pico_stdio_usb)
target_compile_options(fw_drivers_pico2 PRIVATE -Wall -Wextra)
