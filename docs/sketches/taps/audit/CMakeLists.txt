# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/taps/audit): the lead's counted checks of the audit of 2026-12-18. The
# sketch's own taps_main.cpp, built two ways the sketch did not build it: at the compiler's default
# fp contraction, as bench/CMakeLists.txt builds a header stage's workload (names ending
# _default), and, with contraction off as the sketch has it, a linear and a truncated read tap by
# tap (names ending _bytap that the sketch has no kind for). counts.sh configures, builds and
# counts it.
cmake_minimum_required(VERSION 3.20)
project(taps_audit LANGUAGES C CXX)

set(TAPS_CATENAE_ROOT "" CACHE PATH "a checkout of catenae, line.patch applied")
if(NOT TAPS_CATENAE_ROOT)
    message(FATAL_ERROR "set TAPS_CATENAE_ROOT to a checkout of catenae")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${TAPS_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

set(_sketch "${CMAKE_CURRENT_LIST_DIR}/../as_audited")

# The sketch's main with one line changed, so that any kind runs tap by tap at a chunk of 64 when
# AUDIT_BYTAP is defined: the kind still chooses the read.
file(READ "${_sketch}/taps_main.cpp" _main)
string(FIND "${_main}" "#if TAPS_KIND >= 13\n" _found)
if(_found EQUAL -1)
    message(FATAL_ERROR "taps_main.cpp no longer chooses its chunk by TAPS_KIND >= 13")
endif()
string(REPLACE "#if TAPS_KIND >= 13\n" "#if TAPS_KIND >= 13 || defined(AUDIT_BYTAP)\n" _main "${_main}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/taps_main_bytap.cpp" "${_main}")

function(audit_workload name source kind)
    set(_target catenae_icount_callmax_${name})
    add_executable(${_target} "${source}")
    target_compile_definitions(${_target} PRIVATE TAPS_KIND=${kind} ${ARGN})
    target_include_directories(${_target} PRIVATE "${_sketch}" "${TAPS_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
endfunction()

# At the compiler's default contraction.
foreach(_entry taps8_rest:1 taps8_glide:4 taps8_mix:6 taps8_summed:7 lines8:10 taps8_rest_bytap:13
        taps8_glide_bytap:14 taps8_mix_bytap:16)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    audit_workload(${CMAKE_MATCH_1}_default "${_sketch}/taps_main.cpp" ${CMAKE_MATCH_2})
endforeach()

# The other reads in both orders, contraction off as the sketch counts them.
foreach(_entry taps8_rest_linear:2 taps8_rest_trunc:3)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    audit_workload(${CMAKE_MATCH_1} "${_sketch}/taps_main.cpp" ${CMAKE_MATCH_2})
    target_compile_options(catenae_icount_callmax_${CMAKE_MATCH_1} PRIVATE -ffp-contract=off)
    audit_workload(${CMAKE_MATCH_1}_bytap "${CMAKE_CURRENT_BINARY_DIR}/taps_main_bytap.cpp" ${CMAKE_MATCH_2}
                   AUDIT_BYTAP=1)
    target_compile_options(catenae_icount_callmax_${CMAKE_MATCH_1}_bytap PRIVATE -ffp-contract=off)
endforeach()
