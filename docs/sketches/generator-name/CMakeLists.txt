# Throwaway: what a generator's type finds. Built against a checkout with generator_name.patch
# applied, named by CATENAE_SOURCE.
cmake_minimum_required(VERSION 3.21)
project(generator_name CXX)
set(CATENAE_SOURCE "" CACHE PATH "a checkout of catenae with generator_name.patch applied")
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "")
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "")
add_subdirectory(${CATENAE_SOURCE} catenae)
add_executable(host_check host_check.cpp)
target_link_libraries(host_check PRIVATE catenae::catenae catenae::trap_handler)
