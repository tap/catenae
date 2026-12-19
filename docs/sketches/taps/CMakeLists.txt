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

# The host's checks, with contraction off as the library's battery is built; and again under the
# address and undefined-behaviour sanitizers, where the compiler has them.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(measure measure.cpp)
    target_include_directories(measure PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(measure PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(measure PRIVATE -ffp-contract=off)

    add_executable(measure_san measure.cpp)
    target_include_directories(measure_san PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(measure_san PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(measure_san PRIVATE -ffp-contract=off -g -fsanitize=address,undefined -fno-sanitize-recover=all)
    target_link_options(measure_san PRIVATE -fsanitize=address,undefined)
endif()

# The counted workloads, one image each, at the compiler's default fp contraction, as
# bench/CMakeLists.txt builds a header stage's workload (taps_main.cpp says what each is):
#   name : TAPS_SHAPE : taps : read (0 truncated, 1 linear, 2 Hermite) : channels in : both orders
set(TAPS_WORKLOADS
    taps8_rest_trunc:rest:8:0:1:both      taps8_rest_linear:rest:8:1:1:both     taps8_rest:rest:8:2:1:both
    taps16_rest:rest:16:2:1:both          taps1_rest:rest:1:2:1:both            taps8_rest_stereo:rest:8:2:2:both
    taps8_mix:mix:8:2:1:both              taps8_summed:summed:8:2:1:both
    taps8_glide_trunc:glide:8:0:1:both    taps8_glide_linear:glide:8:1:1:both   taps8_glide:glide:8:2:1:both
    taps1_glide:glide:1:2:1:both          taps8_one_glide:one_glide:8:2:1:both  taps8_retime:retime:8:2:1:both
    lines8_trunc:lines:8:0:1:one          lines8_linear:lines:8:1:1:one         lines8:lines:8:2:1:one
    design8:design:8:2:1:one)
set(_shapes rest glide one_glide retime mix summed lines design)

function(taps_workload name shape taps read channels by_tap)
    set(_target catenae_icount_callmax_${name})
    list(FIND _shapes ${shape} _index)
    add_executable(${_target} taps_main.cpp)
    target_compile_definitions(${_target} PRIVATE TAPS_SHAPE=${_index} TAPS_TAPS=${taps} TAPS_READ=${read}
                                                  TAPS_CH=${channels} TAPS_BY_TAP=${by_tap})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${TAPS_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
endfunction()

foreach(_entry IN LISTS TAPS_WORKLOADS)
    string(REPLACE ":" ";" _fields "${_entry}")
    list(GET _fields 0 _name)
    list(GET _fields 1 _shape)
    list(GET _fields 2 _taps)
    list(GET _fields 3 _read)
    list(GET _fields 4 _channels)
    list(GET _fields 5 _orders)
    if(_orders STREQUAL "both")
        taps_workload(${_name}_byframe ${_shape} ${_taps} ${_read} ${_channels} 0)
        taps_workload(${_name}_bytap ${_shape} ${_taps} ${_read} ${_channels} 1)
    else()
        taps_workload(${_name} ${_shape} ${_taps} ${_read} ${_channels} 0)
    endif()
endforeach()
