# Drivers da Pico 2 (L1): únicos arquivos que incluem cabeçalhos do Pico SDK.
add_library(fw_drivers_pico2 STATIC
    time_pico.c
    led_pico.c
    log_pico.c
    chip_info.c
    hx711_pio.c
    flash_pico.c
    stepper_pio.c
    pulse_meter_pio.c
    inputs_pico.c
    grips_pico.c
)
pico_generate_pio_header(fw_drivers_pico2 ${CMAKE_CURRENT_LIST_DIR}/hx711.pio)
pico_generate_pio_header(fw_drivers_pico2 ${CMAKE_CURRENT_LIST_DIR}/stepgen.pio)
pico_generate_pio_header(fw_drivers_pico2 ${CMAKE_CURRENT_LIST_DIR}/pulse_meter.pio)
target_include_directories(fw_drivers_pico2 PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../hal
    ${CMAKE_CURRENT_SOURCE_DIR}/../board
    ${CMAKE_CURRENT_SOURCE_DIR}/../services
    ${CMAKE_CURRENT_SOURCE_DIR}/../config)
target_link_libraries(fw_drivers_pico2 PUBLIC pico_stdlib hardware_gpio hardware_pio hardware_clocks hardware_flash pico_flash pico_stdio_usb fw_services)
target_compile_options(fw_drivers_pico2 PRIVATE -Wall -Wextra)
