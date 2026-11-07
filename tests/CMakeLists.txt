# Testes de PC (host): compilam os MESMOS arquivos de src/services e src/app do firmware.
cmake_minimum_required(VERSION 3.13)
project(tracao_fw_tests C)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(TRACAO_SANITIZE "ASan/UBSan (Linux/macOS)" OFF)
if(TRACAO_SANITIZE)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../src/services services)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../src/app app)

enable_testing()
foreach(t crc16 crc32 motion_profile test_end machine_fsm load_cell cal_store cal_cli period_ring step_gen stepper_ctl bench_cli debounce safety inputs_ctl proto_json tare_guard)
    add_executable(test_${t} test_${t}.c fake_grips.c)
    target_link_libraries(test_${t} PRIVATE fw_app fw_services)
    target_compile_options(test_${t} PRIVATE -Wall -Wextra)
    add_test(NAME ${t} COMMAND test_${t})
endforeach()

# o sequenciador usa o HAL do passo simulado com tempo (fake_stepper.h)
add_executable(test_sequencer test_sequencer.c fake_grips.c)
target_link_libraries(test_sequencer PRIVATE fw_app fw_services)
target_compile_options(test_sequencer PRIVATE -Wall -Wextra)
add_test(NAME sequencer COMMAND test_sequencer)
