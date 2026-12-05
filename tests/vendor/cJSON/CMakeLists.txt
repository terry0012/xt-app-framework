# cJSON — vendored, unmodified upstream sources.
# Built as a static library so that framework code links it like SQLite3.
cmake_minimum_required(VERSION 3.10)
project(cJSON VERSION 1.7.18 LANGUAGES C)

add_library(cJSON STATIC cJSON.c)
target_include_directories(cJSON PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
set_target_properties(cJSON PROPERTIES C_STANDARD 99)
