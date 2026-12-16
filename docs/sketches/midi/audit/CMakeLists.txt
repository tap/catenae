# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/midi/audit): the lead's checks for the MIDI design's audit, built against
# the library as the sketch is (MIDI_CATENAE_ROOT, a checkout). Its own check_failed prints the code.
cmake_minimum_required(VERSION 3.20)
project(midi_audit LANGUAGES C CXX)

set(MIDI_CATENAE_ROOT "" CACHE PATH "a checkout of catenae")
if(NOT MIDI_CATENAE_ROOT)
    message(FATAL_ERROR "set MIDI_CATENAE_ROOT to a checkout of catenae")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${MIDI_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

add_executable(lead_check lead_check.cpp)
target_include_directories(lead_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}/.." "${MIDI_CATENAE_ROOT}/examples")
target_link_libraries(lead_check PRIVATE catenae::catenae)
target_compile_options(lead_check PRIVATE -ffp-contract=off -fno-exceptions -fno-rtti)
