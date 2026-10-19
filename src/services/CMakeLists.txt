# Serviços: C puro, sem Pico SDK. Compilados igualmente no firmware e nos testes de PC.
add_library(fw_services STATIC
    crc16.c
    crc32.c
    load_cell.c
    cal_store.c
    period_ring.c
    step_gen.c
    motion_profile.c
    test_end.c
    debounce.c
    safety.c
)
target_include_directories(fw_services PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../hal
    ${CMAKE_CURRENT_SOURCE_DIR}/../config)
target_link_libraries(fw_services PUBLIC m)
target_compile_options(fw_services PRIVATE -Wall -Wextra -Wconversion -Wdouble-promotion -Werror)
