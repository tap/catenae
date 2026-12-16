# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/key): the keyed dynamics docs/design/key.md measures, built against
# the library with key.patch applied (KEY_CATENAE_ROOT, a worktree; README.md says how). Not
# part of catenae's build.
cmake_minimum_required(VERSION 3.20)
project(key_sketch LANGUAGES C CXX)

set(KEY_CATENAE_ROOT "" CACHE PATH "a checkout of catenae with key.patch applied")
if(NOT KEY_CATENAE_ROOT)
    message(FATAL_ERROR "set KEY_CATENAE_ROOT to a checkout with key.patch applied")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${KEY_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

if(NOT CMAKE_CROSSCOMPILING)
    foreach(_program host_check measure chain_check)
        add_executable(${_program} ${_program}.cpp)
        target_include_directories(${_program} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${KEY_CATENAE_ROOT}/tests/fixtures")
        target_link_libraries(${_program} PRIVATE catenae::catenae catenae::trap_handler)
        target_compile_options(${_program} PRIVATE -ffp-contract=off)
    endforeach()
    # Its own handler: it does not link the trap.
    add_executable(length_check length_check.cpp)
    target_include_directories(length_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(length_check PRIVATE catenae::catenae)
endif()

# The generic harness over the keyed stages, where a GoogleTest is given: KEY_GTEST_INCLUDE its
# include directory, KEY_GTEST_LIBRARIES its gtest and gtest_main (the patched checkout's own
# build has both, README.md says where).
set(KEY_GTEST_INCLUDE "" CACHE PATH "GoogleTest's include directory")
set(KEY_GTEST_LIBRARIES "" CACHE STRING "GoogleTest's gtest and gtest_main libraries")
if(NOT CMAKE_CROSSCOMPILING AND KEY_GTEST_INCLUDE)
    find_package(Threads REQUIRED)
    add_executable(harness_check harness_check.cpp)
    target_include_directories(harness_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${KEY_CATENAE_ROOT}/tests/support"
                                                     "${KEY_GTEST_INCLUDE}")
    target_link_libraries(harness_check PRIVATE catenae::catenae catenae::trap_handler ${KEY_GTEST_LIBRARIES}
                                                Threads::Threads)
    target_compile_options(harness_check PRIVATE -ffp-contract=off -fno-exceptions -fno-rtti)
endif()

# The counted workloads, one image a kind (key_main.cpp lists them).
set(KEY_SCENARIOS
    comp:1 comp_sketch:2 comp_key1:3 comp_key2:4 comp_deess:5 comp_key1_hp:6 exp_key1:7 agc:8 agc_key1:9
    comp_q31:10 comp_q31_key1:11 comp_q31_deess:12 agc_q31:13 agc_q31_key1:14 comp_chain:15
    comp_key1_chain:16 comp_key1_held:17 comp_q15:18 comp_q15_key1:19 comp_key1_hp_held:20 exp:21 exp_sketch:22
    agc_key2:23 agc_q31_key2:24 exp_q31:25 exp_q31_key1:26 agc_q15:27 agc_q15_key1:28)
foreach(_entry IN LISTS KEY_SCENARIOS)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} key_main.cpp)
    target_compile_definitions(${_target} PRIVATE KEY_KIND=${CMAKE_MATCH_2})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${KEY_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
endforeach()
