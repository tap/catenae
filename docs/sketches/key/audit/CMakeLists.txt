# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/key/audit): the lead's workloads for the key design's audit, built as
# the sketch's are (KEY_CATENAE_ROOT, a checkout with key.patch applied) and counted by
# ../count.py, whose prefix they share.
cmake_minimum_required(VERSION 3.20)
project(key_audit LANGUAGES C CXX)

set(KEY_CATENAE_ROOT "" CACHE PATH "a checkout of catenae with key.patch applied")
if(NOT KEY_CATENAE_ROOT)
    message(FATAL_ERROR "set KEY_CATENAE_ROOT to a checkout with key.patch applied")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${KEY_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

foreach(_entry exp_lib:1 exp_key1:2 comp_lib:3 comp_key1:4)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} expander_main.cpp)
    target_compile_definitions(${_target} PRIVATE AUDIT_KIND=${CMAKE_MATCH_2})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}/.." "${KEY_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
endforeach()
