# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/midi/audit): the lead's checks for the MIDI design's audit, built against
# the library as the sketch is (MIDI_CATENAE_ROOT, a checkout), over the sketch's header as it was
# audited, at 7fb7268 (as_audited/). Its own check_failed prints the code.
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
target_include_directories(lead_check PRIVATE "${CMAKE_CURRENT_LIST_DIR}/as_audited" "${MIDI_CATENAE_ROOT}/examples")
target_link_libraries(lead_check PRIVATE catenae::catenae)
target_compile_options(lead_check PRIVATE -ffp-contract=off -fno-exceptions -fno-rtti)

# The torn read: the sketch's reader, and a copy of the header with the first form put back.
find_package(Threads REQUIRED)
file(READ "${CMAKE_CURRENT_LIST_DIR}/as_audited/midi_sketch.h" midi_sketch_text)
string(REPLACE "cd::atomic_load_relaxed(st.published) == n" "cd::atomic_load_relaxed(st.published) - n < 2u"
       midi_first_form "${midi_sketch_text}")
if(midi_first_form STREQUAL midi_sketch_text)
    message(FATAL_ERROR "the reader's test is not where the audit's copy expects it")
endif()
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/first_form/midi_sketch.h" "${midi_first_form}")
foreach(target torn torn_first_form)
    add_executable(${target} torn.cpp)
    target_link_libraries(${target} PRIVATE catenae::catenae Threads::Threads)
    target_compile_options(${target} PRIVATE -O2 -fno-exceptions -fno-rtti)
endforeach()
target_include_directories(torn PRIVATE "${CMAKE_CURRENT_LIST_DIR}/as_audited")
target_include_directories(torn_first_form PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/first_form")
