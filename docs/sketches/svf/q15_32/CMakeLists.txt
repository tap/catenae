# Copyright 2026 Timothy Place
#
# Throwaway evidence for P1 (docs/design/svf.md section 15). Configured by measure_q15_32.sh,
# never by the library's own build: catenae as a subdirectory, and beside it
#
#   sketch_icount_q15_32_h<H>_<N>, sketch_icount_q15_32_ramp_h<H>_<N>
#                               the 32-bit kernel (icount_main.cpp) at H bits of headroom
#   sketch_icount_q15_64_<N>, sketch_icount_q15_64_ramp_<N>
#                               the library's q15 stage, bench/icount/svf_main.cpp itself
#   sketch_icount_biquad_q15    butterworth<q15, 2, 4>, bench/icount/recursive_main.cpp itself
#   sketch_icount_harness       icount_main.cpp with no filter: the input copied to the output
#   sketch_battery              on a host: the steps, zero input and saturation (battery.cpp)
cmake_minimum_required(VERSION 3.25)
project(catenae_sketch_svf_q15_32 LANGUAGES C CXX)

get_filename_component(_repo "${CMAKE_CURRENT_SOURCE_DIR}/../../../.." ABSOLUTE)
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${_repo}" catenae)

function(sketch_workload name source)
    add_executable(${name} ${source})
    target_compile_definitions(${name} PRIVATE ${ARGN})
    target_include_directories(${name} PRIVATE "${_repo}/tools/probe" "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(${name} PRIVATE catenae::catenae catenae::trap_handler)
endfunction()

foreach(_s IN ITEMS 1 2 4)
    foreach(_h IN ITEMS 4 5 6 7 8)
        sketch_workload(sketch_icount_q15_32_h${_h}_${_s} icount_main.cpp SKETCH_H=${_h} SKETCH_SECTIONS=${_s} SKETCH_RAMP=0)
        sketch_workload(sketch_icount_q15_32_ramp_h${_h}_${_s} icount_main.cpp SKETCH_H=${_h} SKETCH_SECTIONS=${_s}
                        SKETCH_RAMP=1)
    endforeach()
    sketch_workload(sketch_icount_q15_64_${_s} "${_repo}/bench/icount/svf_main.cpp" CATENAE_SVF_SECTIONS=${_s}
                    CATENAE_SVF_RAMP=0 CATENAE_SVF_T=catenae::q15 CATENAE_SVF_FIXED=1)
    sketch_workload(sketch_icount_q15_64_ramp_${_s} "${_repo}/bench/icount/svf_main.cpp" CATENAE_SVF_SECTIONS=${_s}
                    CATENAE_SVF_RAMP=1 CATENAE_SVF_T=catenae::q15 CATENAE_SVF_FIXED=1)
endforeach()
sketch_workload(sketch_icount_biquad_q15 "${_repo}/bench/icount/recursive_main.cpp" CATENAE_RECURSIVE_KIND=1)
target_include_directories(sketch_icount_biquad_q15 PRIVATE "${_repo}/examples")
sketch_workload(sketch_icount_harness icount_main.cpp SKETCH_HARNESS=1)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Generic")
    add_executable(sketch_battery battery.cpp)
    target_include_directories(sketch_battery PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(sketch_battery PRIVATE catenae::catenae catenae::trap_handler)
endif()
