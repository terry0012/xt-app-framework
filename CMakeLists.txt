cmake_minimum_required(VERSION 3.16)
project(xt_app_framework C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(XT_FW_BUILD_TESTS "Build the unit tests" ON)

# Module directories are the include roots; consumers add these to their
# include path (no extra prefix layer is imposed by this repository).
set(XT_FW_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/common
    ${CMAKE_CURRENT_SOURCE_DIR}/pms
    ${CMAKE_CURRENT_SOURCE_DIR}/wms
    ${CMAKE_CURRENT_SOURCE_DIR}/ams
    ${CMAKE_CURRENT_SOURCE_DIR}/feature
    ${CMAKE_CURRENT_SOURCE_DIR}/runtimes
    ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/json
    ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/native
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cJSON)

file(GLOB_RECURSE XT_FW_SOURCES CONFIGURE_DEPENDS
     ${CMAKE_CURRENT_SOURCE_DIR}/common/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/pms/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/wms/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/ams/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/feature/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/*.c)
list(APPEND XT_FW_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cJSON/cJSON.c)

add_library(xt_app_framework STATIC ${XT_FW_SOURCES})
target_include_directories(xt_app_framework PUBLIC ${XT_FW_INCLUDE_DIRS})
target_compile_options(xt_app_framework PRIVATE -Wall -Wextra -Werror)
# The framework depends only on POSIX + libc; no OS/HAL abstraction layer.

if(XT_FW_BUILD_TESTS)
    enable_testing()
    file(GLOB XT_FW_TESTS CONFIGURE_DEPENDS
         ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.c)
    foreach(test_src ${XT_FW_TESTS})
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name}
            ${test_src}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/xt_fakes.c)
        target_link_libraries(${test_name} PRIVATE xt_app_framework)
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/tests)
        target_compile_options(${test_name} PRIVATE -Wall -Wextra -Werror)
        # Tests load packages from ./examples/apps, so run from the repo root.
        add_test(NAME ${test_name} COMMAND ${test_name}
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endforeach()
endif()