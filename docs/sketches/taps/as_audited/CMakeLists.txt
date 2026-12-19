# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/taps): the multitap docs/design/taps.md measures, built against a
# checkout of the library with line.patch applied (TAPS_CATENAE_ROOT; README.md says how). Not
# part of catenae's build.
cmake_minimum_required(VERSION 3.20)
project(taps_sketch LANGUAGES C CXX)

set(TAPS_CATENAE_ROOT "" CACHE PATH "a checkout of catenae, line.patch applied")
if(NOT TAPS_CATENAE_ROOT)
    message(FATAL_ERROR "set TAPS_CATENAE_ROOT to a checkout of catenae")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${TAPS_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(measure measure.cpp)
    target_include_directories(measure PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(measure PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(measure PRIVATE -ffp-contract=off)
endif()

# The counted workloads, one image a kind (taps_main.cpp lists them).
set(TAPS_SCENARIOS
    taps8_rest:1 taps8_rest_linear:2 taps8_rest_trunc:3 taps8_glide:4 taps16_rest:5 taps8_mix:6 taps8_summed:7
    taps8_one_glide:8 taps8_rest_stereo:9 lines8:10 taps1_rest:11 taps1_glide:12 taps8_rest_bytap:13
    taps8_glide_bytap:14 taps16_rest_bytap:15 taps8_mix_bytap:16)
foreach(_entry IN LISTS TAPS_SCENARIOS)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} taps_main.cpp)
    target_compile_definitions(${_target} PRIVATE TAPS_KIND=${CMAKE_MATCH_2})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${TAPS_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(${_target} PRIVATE -ffp-contract=off)
endforeach()
