# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/third-band, E8 and E9): the skeleton's workloads, built against the
# library as the ratchet's are. Not part of catenae's build.
#
#   cmake -S docs/sketches/third-band -B build-tb -DCMAKE_BUILD_TYPE=Release \
#         -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
#   cmake --build build-tb -j 4
cmake_minimum_required(VERSION 3.20)
project(third_band_sketch LANGUAGES CXX)

set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../.." catenae EXCLUDE_FROM_ALL)

include("${CMAKE_CURRENT_LIST_DIR}/scenarios.cmake")
foreach(_entry IN LISTS TB_SCENARIOS)
    string(REPLACE ":" ";" _parts "${_entry}")
    list(GET _parts 0 _name)
    list(GET _parts 1 _id)
    set(_target catenae_icount_callmax_${_name})
    add_executable(${_target} tb_main.cpp)
    target_compile_definitions(${_target} PRIVATE TB_SCENARIO=${_id})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/../../../tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
endforeach()

# The host's check of the skeleton itself (E3): not built for a bare-metal target.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Generic")
    add_executable(host_check host_check.cpp)
    target_include_directories(host_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(host_check PRIVATE catenae::catenae catenae::trap_handler)
endif()
