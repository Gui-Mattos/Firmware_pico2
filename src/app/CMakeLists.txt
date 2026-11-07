# Aplicação: máquinas de estado e sequenciador. C puro, sem Pico SDK.
add_library(fw_app STATIC
    machine_fsm.c
    cal_cli.c
    stepper_ctl.c
    bench_cli.c
    inputs_ctl.c
    sequencer.c
    supervisor.c
    proto_json.c
    tare_guard.c
)
target_include_directories(fw_app PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../hal
    ${CMAKE_CURRENT_SOURCE_DIR}/../config)
target_link_libraries(fw_app PUBLIC fw_services)
target_compile_options(fw_app PRIVATE -Wall -Wextra -Wconversion -Wdouble-promotion -Werror)
