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

# From the second review: the clash rule against its definition, over 676 pairs of stages.
add_executable(clash_pairs clash_pairs.cpp)
target_include_directories(clash_pairs PRIVATE ${CATENAE_SOURCE}/tests/fixtures)
target_link_libraries(clash_pairs PRIVATE catenae::catenae catenae::trap_handler)

# From the second review: a design that a conversion could reach picks the constructor it picked.
add_executable(design_conversion design_conversion.cpp)
target_link_libraries(design_conversion PRIVATE catenae::catenae catenae::trap_handler)
