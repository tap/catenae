# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/control): the workloads docs/design/control.md counts, built against
# the library as the ratchet's are. Not part of catenae's build.
#
#   cmake -S docs/sketches/control -B build-control-m4f -DCMAKE_BUILD_TYPE=Release \
#         -DCMAKE_TOOLCHAIN_FILE=$PWD/cmake/arm-cortex-m4-mps2.cmake -DCATENAE_M4_FPU=ON
#   cmake --build build-control-m4f -j 4
#   python3 docs/sketches/control/count.py m4f build-control-m4f PLUGIN.so
cmake_minimum_required(VERSION 3.20)
project(control_sketch LANGUAGES C CXX)

set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${CMAKE_CURRENT_LIST_DIR}/../../.." catenae EXCLUDE_FROM_ALL)

# name:kind:type:fixed:channels
set(SK_SCENARIOS
    chain3_whole:8:float:0:2 chain3_split:9:float:0:2 chain6_whole:10:float:0:2 chain6_split:11:float:0:2
    octaves_libm_f32:12:float:0:2 octaves_fit_f32:13:float:0:2 octaves_fit_q31:13:catenae::q31:1:2
    g_tan_f32:15:float:0:2 g_fit_f32:16:float:0:2 g_fit_q31:16:catenae::q31:1:2
    ctl_extra_f32_2:7:float:0:2 ctl_g_f32_2:6:float:0:2 ctl_g_q31_2:6:catenae::q31:1:2
    ctl_fit_ramp_f32_2:17:float:0:2 ctl_fit_ramp_q31_2:17:catenae::q31:1:2)
foreach(_ch 1 2 8)
    list(APPEND SK_SCENARIOS
        svf_steady_f32_${_ch}:1:float:0:${_ch} svf_ramp_f32_${_ch}:2:float:0:${_ch}
        ctl_tan_f32_${_ch}:3:float:0:${_ch} ctl_fit_f32_${_ch}:4:float:0:${_ch}
        svf_steady_q31_${_ch}:1:catenae::q31:1:${_ch} svf_ramp_q31_${_ch}:2:catenae::q31:1:${_ch}
        ctl_fit_q31_${_ch}:4:catenae::q31:1:${_ch} ctl_fit_fast_q31_${_ch}:5:catenae::q31:1:${_ch}
        svf_steady_q15_${_ch}:1:catenae::q15:1:${_ch} ctl_fit_q15_${_ch}:4:catenae::q15:1:${_ch}
        svf_ramp_long_f32_${_ch}:18:float:0:${_ch} svf_ramp_long_q31_${_ch}:18:catenae::q31:1:${_ch})
endforeach()
list(APPEND SK_SCENARIOS svf_bare_f32_2:19:float:0:2 svf_bare_q31_2:19:catenae::q31:1:2)

foreach(_entry IN LISTS SK_SCENARIOS)
    string(REGEX MATCH "^([^:]+):([0-9]+):(.+):([01]):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} control_main.cpp)
    target_compile_definitions(${_target} PRIVATE SK_KIND=${CMAKE_MATCH_2} SK_T=${CMAKE_MATCH_3}
                                                  SK_FIXED=${CMAKE_MATCH_4} SK_CH=${CMAKE_MATCH_5})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CMAKE_CURRENT_LIST_DIR}/../../../tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
endforeach()

# The host's programs: not built for a bare-metal target. host_check holds the skeleton against the
# model's words and the library's filter, exhaust measures the fits over every word, limit holds a
# control that does not move against the designed stage, report_range holds
# what a design over a range reports against the designs inside it, and promise_witness holds the
# model's witness of a range the count accepts against the library's make() and its kernel.
if(NOT CMAKE_CROSSCOMPILING)
    find_package(Threads REQUIRED)
    foreach(_program host_check exhaust limit report_range promise_witness)
        add_executable(${_program} ${_program}.cpp)
        target_include_directories(${_program} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
        target_link_libraries(${_program} PRIVATE catenae::catenae catenae::trap_handler Threads::Threads)
    endforeach()
endif()
