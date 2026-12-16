# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/cancellers/joint): the coupled update's counted workloads, built against
# the library as it is (the diagonal form) and against the include directory of a copy with
# joint.patch applied (JOINT_PATCHED_INCLUDE; run.sh makes one), whose canceller.h takes the
# patched one's place; no compiled source of the library includes canceller.h. The coupled Kalman
# form is the design's, its clamp and its floor on. Not part of catenae's build.
cmake_minimum_required(VERSION 3.20)
project(joint_sketch LANGUAGES C CXX)

get_filename_component(JOINT_CATENAE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
set(JOINT_PATCHED_INCLUDE "" CACHE PATH "the include directory of a copy with joint.patch applied")
if(NOT JOINT_PATCHED_INCLUDE)
    message(FATAL_ERROR "set JOINT_PATCHED_INCLUDE to a patched copy's include directory")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${JOINT_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

# kind:refs; each core's library form at one reference and two, and the coupled Kalman form and the
# coupled NLMS form where there are two.
foreach(_entry IN ITEMS feedback1:1 feedback2:2 echo1:3 echo2:4)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_kind ${CMAKE_MATCH_1})
    set(_number ${CMAKE_MATCH_2})
    set(_arms diagonal nlms)
    if(_kind MATCHES "2$")
        list(APPEND _arms coupled nlms_coupled)
    endif()
    foreach(_arm IN LISTS _arms)
        set(_target catenae_joint_${_kind}_${_arm})
        add_executable(${_target} count_main.cpp)
        target_compile_definitions(${_target} PRIVATE COUNT_KIND=${_number})
        if(_arm STREQUAL "coupled")
            target_include_directories(${_target} BEFORE PRIVATE "${JOINT_PATCHED_INCLUDE}")
            target_compile_definitions(${_target} PRIVATE CATENAE_EXPLORE_JOINT CATENAE_EXPLORE_JOINT_CLAMP
                                                          CATENAE_EXPLORE_JOINT_FLOOR)
        endif()
        if(_arm MATCHES "^nlms")
            target_compile_definitions(${_target} PRIVATE COUNT_NLMS)
        endif()
        if(_arm STREQUAL "nlms_coupled")
            target_include_directories(${_target} BEFORE PRIVATE "${JOINT_PATCHED_INCLUDE}")
            target_compile_definitions(${_target} PRIVATE CATENAE_EXPLORE_NLMS_COUPLED)
        endif()
        target_include_directories(${_target} PRIVATE "${JOINT_CATENAE_ROOT}/tools/probe")
        target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
        target_compile_options(${_target} PRIVATE -ffp-contract=off)
    endforeach()
endforeach()
