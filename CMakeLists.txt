cmake_minimum_required(VERSION 3.16)
project(xt_app_framework C)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

option(XT_FW_BUILD_TESTS "Build the unit tests" ON)
option(XT_FW_JSON        "Build the JSON page runtime (manifest parsing is always required)" ON)

# cJSON is required: manifests are JSON, so even a native-only build needs a
# parser. It is not vendored for production — the host normally provides one
# shared copy (recommended: reuse it from the UI layer too).
set(XT_FW_CJSON_TARGET "cJSON" CACHE STRING "Existing cJSON CMake target to reuse")
set(XT_FW_CJSON_DIR    ""      CACHE PATH   "cJSON source dir (cJSON.c / cJSON.h)")
set(XT_FW_CJSON_INCLUDE_DIR "" CACHE PATH   "cJSON header dir (needed when reusing a target)")

set(XT_FW_INCLUDE_DIRS
    ${CMAKE_CURRENT_SOURCE_DIR}/common
    ${CMAKE_CURRENT_SOURCE_DIR}/pms
    ${CMAKE_CURRENT_SOURCE_DIR}/wms
    ${CMAKE_CURRENT_SOURCE_DIR}/ams
    ${CMAKE_CURRENT_SOURCE_DIR}/feature
    ${CMAKE_CURRENT_SOURCE_DIR}/runtimes
    ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/native)

file(GLOB XT_FW_SOURCES CONFIGURE_DEPENDS
     ${CMAKE_CURRENT_SOURCE_DIR}/common/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/pms/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/wms/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/ams/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/feature/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/*.c
     ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/native/*.c)

if(XT_FW_JSON)
    list(APPEND XT_FW_INCLUDE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/json)
    file(GLOB XT_FW_JSON_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/runtimes/json/*.c)
    list(APPEND XT_FW_SOURCES ${XT_FW_JSON_SOURCES})
endif()

# --- resolve cJSON (always required) ---------------------------------------
set(XT_FW_CJSON_LIB "")
# Accept the common target names so a plain add_subdirectory(cJSON) just works
# (upstream DaveGamble/cJSON builds a target named `cjson`).
set(_XT_FW_CJSON_FROM_TARGET OFF)
foreach(_cand ${XT_FW_CJSON_TARGET} cJSON cjson cJSON-static cjson-static)
    if(_cand AND TARGET ${_cand})
        set(XT_FW_CJSON_LIB ${_cand})
        set(_XT_FW_CJSON_FROM_TARGET ON)
        break()
    endif()
endforeach()

if(NOT XT_FW_CJSON_LIB AND XT_FW_CJSON_DIR)
    add_library(xt_fw_cjson STATIC ${XT_FW_CJSON_DIR}/cJSON.c)
    target_include_directories(xt_fw_cjson PUBLIC ${XT_FW_CJSON_DIR})
    set(XT_FW_CJSON_LIB xt_fw_cjson)
elseif(NOT XT_FW_CJSON_LIB AND XT_FW_BUILD_TESTS
       AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor/cJSON/cJSON.c)
    # Test-only copy so this repository's suite builds offline; never installed.
    add_library(xt_fw_cjson STATIC ${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor/cJSON/cJSON.c)
    target_include_directories(xt_fw_cjson PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tests/vendor/cJSON)
    set(XT_FW_CJSON_LIB xt_fw_cjson)
elseif(NOT XT_FW_CJSON_LIB)
    include(FetchContent)
    FetchContent_Declare(cjson
        URL https://github.com/DaveGamble/cJSON/archive/refs/tags/v1.7.18.tar.gz)
    FetchContent_MakeAvailable(cjson)
    if(TARGET cJSON)
        set(XT_FW_CJSON_LIB cJSON)
    elseif(TARGET cjson)
        set(XT_FW_CJSON_LIB cjson)
    endif()
    message(STATUS "xt_app_framework: cJSON via FetchContent (${XT_FW_CJSON_LIB})")
endif()

add_library(xt_app_framework STATIC ${XT_FW_SOURCES})
target_include_directories(xt_app_framework PUBLIC ${XT_FW_INCLUDE_DIRS})
target_compile_options(xt_app_framework PRIVATE -Wall -Wextra -Werror)
# PRIVATE: for a static library CMake still propagates this to final linkers.
target_link_libraries(xt_app_framework PRIVATE ${XT_FW_CJSON_LIB})

# Reusing an existing target often gives no include dirs (upstream cJSON does
# not export them), so accept an explicit header directory.
if(_XT_FW_CJSON_FROM_TARGET)
    if(XT_FW_CJSON_INCLUDE_DIR)
        target_include_directories(xt_app_framework PRIVATE ${XT_FW_CJSON_INCLUDE_DIR})
    else()
        get_target_property(_cjson_incs ${XT_FW_CJSON_LIB} INTERFACE_INCLUDE_DIRECTORIES)
        if(NOT _cjson_incs)
            message(WARNING "xt_app_framework: reusing target '${XT_FW_CJSON_LIB}' "
                            "which exports no include dirs; set XT_FW_CJSON_INCLUDE_DIR")
        endif()
    endif()
endif()

if(XT_FW_BUILD_TESTS AND NOT XT_FW_JSON)
    message(WARNING "xt_app_framework: test suite requires XT_FW_JSON=ON; "
                    "building the library only (set XT_FW_BUILD_TESTS=OFF to silence)")
endif()

if(XT_FW_BUILD_TESTS AND XT_FW_JSON)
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
        add_test(NAME ${test_name} COMMAND ${test_name}
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endforeach()
endif()