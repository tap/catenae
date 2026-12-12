# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/oscillator): the skeleton docs/design/oscillator.md counts, built
# against the library as the ratchet's workloads are. Not part of catenae's build.
#
#   cmake -S docs/sketches/oscillator -B build-oscillator -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-oscillator -j 4
#   python3 docs/sketches/oscillator/model.py vectors build-oscillator/vectors.txt
#   build-oscillator/host_check build-oscillator/vectors.txt
#
#   cmake -S docs/sketches/oscillator -B build-oscillator-m4f -DCMAKE_BUILD_TYPE=Release \
#         -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
#   cmake --build build-oscillator-m4f -j 4
#   python3 docs/sketches/oscillator/count.py m4f build-oscillator-m4f PLUGIN.so
cmake_minimum_required(VERSION 3.20)
project(oscillator_sketch LANGUAGES C CXX)

set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../.." catenae EXCLUDE_FROM_ALL)

# name:kind (oscillator_main.cpp lists them)
set(OS_SCENARIOS
    tone_chain:1 tone:2 saw_free:3 pulse_free:4 triangle_free:5 sine_free:6 saw_free_high:7 saw_free_chain:8
    saw_fm:9 saw_fm_still:10 sine_fm:11 saw_sync:12 saw_fm_sync:13 phasor:14 phasor_fm:15
    saw4_free:16 saw4_free_high:17 saw4_fm:18 saw_x2_down2:19 saw_x2_iir_down2:20
    saw_only_rt:21 sine_only_rt:22 saw_free_mono:23 triangle_fm:24 pulse_sync:25 pulse_free_high:26
    tone_rt:27 saw_free_rt:28 pulse_free_rt:29 triangle_free_rt:30 sine_free_rt:31
    saw_fm_rt:32 saw_sync_rt:33 saw_fm_sync_rt:34 saw_fm_rounded:35
    saw4_free_rt:36 saw_free_high_rt:37 saw4_free_high_rt:38
    saw_loops_rt:39 pulse_loops_rt:40 saw_loops_high_rt:41 saw_fm_loops_rt:42
    triangle_free_high:43 saw_sync_loops_rt:44 saw_fm_sync_loops_rt:45 pulse_free_high_rt:46
    triangle_free_high_rt:47)

foreach(_entry IN LISTS OS_SCENARIOS)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} oscillator_main.cpp)
    target_compile_definitions(${_target} PRIVATE OS_KIND=${CMAKE_MATCH_2})
    if(CMAKE_MATCH_1 STREQUAL "saw_fm_rounded")
        target_compile_definitions(${_target} PRIVATE SKETCH_ROUND_CONTROL=1)
    endif()
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/../../../tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
endforeach()

# The host's program: not built for a bare-metal target. host_check holds the skeleton to the
# model's vectors, with contraction off, as the battery is built.
# host_check_not_held is the same program over the skeleton with an edge's fraction not held to 1,
# as it was audited: its section on a restarted frame that begins on an edge fails, which shows
# that host_check reaches the case. twice_chain runs the chain the card names for fewer aliases.
if(NOT CMAKE_CROSSCOMPILING)
    foreach(_program host_check host_check_not_held twice_chain)
        if(_program STREQUAL "twice_chain")
            add_executable(${_program} twice_chain.cpp)
        else()
            add_executable(${_program} host_check.cpp)
        endif()
        target_include_directories(${_program} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
        target_link_libraries(${_program} PRIVATE catenae::catenae catenae::trap_handler)
        if(MSVC)
            target_compile_options(${_program} PRIVATE /fp:precise)
        else()
            target_compile_options(${_program} PRIVATE -ffp-contract=off)
        endif()
    endforeach()
    target_compile_definitions(host_check_not_held PRIVATE SKETCH_FRACTION_NOT_HELD=1)
endif()
