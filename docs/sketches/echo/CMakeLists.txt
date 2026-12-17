# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/echo): the echo docs/design/echo.md measures, built against a checkout
# of the library (ECHO_CATENAE_ROOT; README.md says how). Not part of catenae's build. It reads the
# caller-storage sketch's delay_line_sketch.h and the trial's TapTools delay.
cmake_minimum_required(VERSION 3.20)
project(echo_sketch LANGUAGES C CXX)

set(ECHO_CATENAE_ROOT "" CACHE PATH "a checkout of catenae")
if(NOT ECHO_CATENAE_ROOT)
    message(FATAL_ERROR "set ECHO_CATENAE_ROOT to a checkout of catenae")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${ECHO_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

set(_includes "${CMAKE_CURRENT_LIST_DIR}" "${ECHO_CATENAE_ROOT}/docs/sketches/caller_storage" "${ECHO_CATENAE_ROOT}")

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(measure measure.cpp)
    target_include_directories(measure PRIVATE ${_includes})
    target_link_libraries(measure PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(measure PRIVATE -ffp-contract=off)
    # The audit's lead program (audit/lead.cpp), over the sketch as audited.
    add_executable(lead audit/lead.cpp)
    target_include_directories(lead PRIVATE ${_includes})
    target_link_libraries(lead PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(lead PRIVATE -ffp-contract=off)
endif()

# The counted workloads, one image a kind (echo_main.cpp lists them).
set(ECHO_SCENARIOS
    echo_rest:1 echo_rest_linear:2 echo_rest_trunc:3 echo_glide:4 echo_ramp:5 echo_control:6 echo_rest_mono:7
    echo_svf:8 trial_echo:9 echo_rest_chunk8:10 echo_rest_chunk64:11 echo_no_loop:12 echo_control_trunc:13
    echo_glide_mono:14)
foreach(_entry IN LISTS ECHO_SCENARIOS)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} echo_main.cpp)
    target_compile_definitions(${_target} PRIVATE ECHO_KIND=${CMAKE_MATCH_2})
    target_include_directories(${_target} PRIVATE ${_includes} "${ECHO_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(${_target} PRIVATE -ffp-contract=off)
endforeach()
