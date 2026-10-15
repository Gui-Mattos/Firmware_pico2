# Versão do firmware a partir do git (tags v0.1, v1.0...). Sem git, usa 0.0-nogit.
find_package(Git QUIET)
set(FW_VERSION "0.0-nogit")
if(GIT_FOUND)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --tags --always --dirty
        WORKING_DIRECTORY ${CMAKE_CURRENT_LIST_DIR}/..
        OUTPUT_VARIABLE _desc
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(_desc)
        set(FW_VERSION "${_desc}")
    endif()
endif()
set(FW_VERSION_MAJOR 0)
set(FW_VERSION_MINOR 0)
if(FW_VERSION MATCHES "^v?([0-9]+)\\.([0-9]+)")
    set(FW_VERSION_MAJOR ${CMAKE_MATCH_1})
    set(FW_VERSION_MINOR ${CMAKE_MATCH_2})
endif()
configure_file(${CMAKE_CURRENT_LIST_DIR}/../src/config/fw_version.h.in
               ${CMAKE_BINARY_DIR}/generated/fw_version.h @ONLY)
