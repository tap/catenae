# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/caller_storage): the delay docs/design/caller_storage.md measures,
# built against a checkout of the library (CS_CATENAE_ROOT; README.md says how). Not part of
# catenae's build.
cmake_minimum_required(VERSION 3.20)
project(caller_storage_sketch LANGUAGES C CXX)

set(CS_CATENAE_ROOT "" CACHE PATH "a checkout of catenae")
option(CS_PATCHED "the checkout has backing.patch applied" OFF)
set(CS_GTEST_INCLUDE "" CACHE PATH "GoogleTest's include directory, for harness_check")
set(CS_GTEST_LIBRARIES "" CACHE STRING "gtest_main and gtest, for harness_check")
if(NOT CS_CATENAE_ROOT)
    message(FATAL_ERROR "set CS_CATENAE_ROOT to a checkout of catenae")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${CS_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

if(NOT CMAKE_CROSSCOMPILING)
    foreach(_program host_check measure)
        add_executable(${_program} ${_program}.cpp)
        target_include_directories(${_program} PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
        target_link_libraries(${_program} PRIVATE catenae::catenae catenae::trap_handler)
        target_compile_options(${_program} PRIVATE -ffp-contract=off)
    endforeach()
    # Over the contract's patch alone (CS_PATCHED, the checkout with backing.patch applied).
    if(CS_PATCHED)
        add_executable(chain_check chain_check.cpp)
        target_include_directories(chain_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
        target_link_libraries(chain_check PRIVATE catenae::catenae catenae::trap_handler)
        target_compile_options(chain_check PRIVATE -ffp-contract=off)
        add_executable(length_check length_check.cpp)
        target_include_directories(length_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
        target_link_libraries(length_check PRIVATE catenae::catenae)
        if(CATENAE_CHECKS STREQUAL "audit")
            add_executable(audit_check audit_check.cpp)
            target_include_directories(audit_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
            target_link_libraries(audit_check PRIVATE catenae::catenae)
        endif()
        if(CS_GTEST_INCLUDE)
            add_executable(harness_check harness_check.cpp)
            target_include_directories(harness_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CS_GTEST_INCLUDE}"
                                                             "${CS_CATENAE_ROOT}/tests/support")
            target_link_libraries(harness_check PRIVATE catenae::catenae catenae::trap_handler ${CS_GTEST_LIBRARIES}
                                                        pthread)
            target_compile_options(harness_check PRIVATE -ffp-contract=off -fno-exceptions -fno-rtti)
        endif()
    endif()
endif()

# The counted workloads, one image a kind (delay_main.cpp lists them).
set(CS_SCENARIOS
    delay_fixed:1 trunc_rest:2 linear_rest:3 hermite_rest:4 hermite_fade2:5 hermite_fade3:6 linear_fade2:7
    trunc_fade2:8 hermite_rest_mono:9 hermite_fade3_mono:10 trial_delay:11 hermite_horner_rest:12 reset_2s:13
    linear_fade3:14 trunc_fade3:15)
foreach(_entry IN LISTS CS_SCENARIOS)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} delay_main.cpp)
    target_compile_definitions(${_target} PRIVATE CS_KIND=${CMAKE_MATCH_2})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${CS_CATENAE_ROOT}/tools/probe"
                                                  "${CS_CATENAE_ROOT}")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(${_target} PRIVATE -ffp-contract=off)
    if(CMAKE_MATCH_2 STREQUAL "12")
        target_compile_definitions(${_target} PRIVATE CS_HORNER_READ)
    endif()
endforeach()
