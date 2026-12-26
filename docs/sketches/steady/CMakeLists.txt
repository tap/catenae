# Copyright 2026 Timothy Place
#
# Throwaway: what steady<> answers to, takes and binds. Built against a checkout with steady.patch
# applied, named by CATENAE_SOURCE.
cmake_minimum_required(VERSION 3.25)
project(steady_sketch CXX)
set(CATENAE_SOURCE "" CACHE PATH "a checkout of catenae with steady.patch applied")
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "")
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "")
set(CATENAE_TEST_SUPPORT ON)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-ffp-contract=off>")
endif()
add_subdirectory(${CATENAE_SOURCE} catenae)
add_executable(host_check host_check.cpp)
target_include_directories(host_check PRIVATE ${CATENAE_SOURCE}/tests/fixtures)
target_link_libraries(host_check PRIVATE catenae::catenae catenae::test_support
    catenae::trap_handler GTest::gtest)
add_executable(harness_two_names harness_two_names.cpp)
target_include_directories(harness_two_names PRIVATE ${CATENAE_SOURCE}/tests/fixtures)
target_link_libraries(harness_two_names PRIVATE catenae::catenae catenae::test_support
    catenae::trap_handler GTest::gtest)
