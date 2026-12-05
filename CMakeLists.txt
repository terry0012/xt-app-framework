cmake_minimum_required(VERSION 3.16)
project(xt_app_framework C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Embed a minimal HAL registry + Linux storage backend so the repo builds and
# tests standalone. A host that already provides HAL (e.g. a product BSP) sets
# this OFF and supplies hal_storage_register()/get_ops() itself.
option(XT_FW_EMBED_PLATFORM "Embed minimal HAL registry + Linux storage impl" ON)
option(XT_FW_BUILD_TESTS   "Build the unit tests" ON)

set(XT_FW_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/common
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/pms
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/wms
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/feature
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/runtimes
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/runtimes/json
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/runtimes/native
    ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/ams
    ${CMAKE_CURRENT_SOURCE_DIR}/platform
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cJSON)

file(GLOB_RECURSE XT_FW_SOURCES CONFIGURE_DEPENDS
     ${CMAKE_CURRENT_SOURCE_DIR}/frameworks/*.c)

list(APPEND XT_FW_SOURCES
     ${CMAKE_CURRENT_SOURCE_DIR}/third_party/cJSON/cJSON.c)

if(XT_FW_EMBED_PLATFORM)
    list(APPEND XT_FW_SOURCES
         ${CMAKE_CURRENT_SOURCE_DIR}/platform/hal/hal_registry.c)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        list(APPEND XT_FW_SOURCES
             ${CMAKE_CURRENT_SOURCE_DIR}/platform/linux/hal_storage_impl.c)
    else()
        message(WARNING "XT_FW_EMBED_PLATFORM: no reference storage backend for "
                        "${CMAKE_SYSTEM_NAME}; provide hal_storage_get_ops() yourself")
    endif()
endif()

add_library(xt_app_framework STATIC ${XT_FW_SOURCES})
target_include_directories(xt_app_framework PUBLIC ${XT_FW_INCLUDE_DIRS})
target_compile_options(xt_app_framework PRIVATE -Wall -Wextra -Werror)

if(XT_FW_BUILD_TESTS)
    enable_testing()
    file(GLOB XT_FW_TESTS CONFIGURE_DEPENDS
         ${CMAKE_CURRENT_SOURCE_DIR}/tests/frameworks/test_*.c)
    foreach(test_src ${XT_FW_TESTS})
        get_filename_component(test_name ${test_src} NAME_WE)
        add_executable(${test_name}
            ${test_src}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/frameworks/xt_fakes.c
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/frameworks/xt_test_os.c)
        target_link_libraries(${test_name} PRIVATE xt_app_framework)
        target_include_directories(${test_name} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/frameworks)
        target_compile_options(${test_name} PRIVATE -Wall -Wextra -Werror)
        # Tests load packages from ./examples/apps, so run from the repo root.
        add_test(NAME ${test_name} COMMAND ${test_name}
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endforeach()
endif()