# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/multiband): the sketch the multiband design's numbers come from, a
# project of its own that adds a catenae checkout as a subdirectory, as tests/consumer does, and is
# tested with the test support catenae offers (cmake/catenae_testing.cmake). Not part of catenae's
# build. build.sh configures and builds it; README.md says how.
#
# A part is a directory beside this file with a CMakeLists.txt of its own (seam, crossover, bank,
# holder): this file includes each one it is asked for, or each one it finds, so a part is added by
# adding files in its own directory. A part's CMakeLists.txt calls the six functions below and
# nothing else is asked of it.
#
#   sketch_requires(<part>...)                        another part this one builds on: its sources
#                                                     and targets are configured too. Called first.
#   sketch_add_sources(<src>...)                      compiled into the sketch's library, `sketch`
#   sketch_add_tests(<part> SOURCES <src>... [TIMEOUT <s>] [EMULATED_TIMEOUT <s>])
#                                                     the part's GoogleTest image, sketch_<part>_tests,
#                                                     its tests named <part>.<suite>.<test>
#   sketch_add_program(<part> <name> SOURCES <src>... [DEFINITIONS <def>...] [RUN])
#                                                     a program that prints what it measures,
#                                                     sketch_<part>_<name>, contraction off; with RUN
#                                                     a test on the host, <part>.<name>, that passes
#                                                     where it returns 0
#   sketch_add_workload(<part> <name> SOURCES <src>... [DEFINITIONS <def>...])
#                                                     a counted workload, sketch_icount_<name>, built
#                                                     as bench/CMakeLists.txt builds a header stage's
#   sketch_add_link_gate(<part> <name> [EXPECT_REFUSAL])
#                                                     on an Arm board, the test
#                                                     <part>.link_gate.<name>: the program of that
#                                                     name links no software double, or, with
#                                                     EXPECT_REFUSAL, does
#
# Each target of a part is a dependency of the target sketch_part_<part>, and each test carries the
# label <part>: `cmake --build DIR --target sketch_part_seam`, `ctest --test-dir DIR -L '^seam$'`.
cmake_minimum_required(VERSION 3.25)
project(multiband_sketch LANGUAGES CXX)

get_filename_component(_sketch_default_root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(SKETCH_CATENAE_ROOT "${_sketch_default_root}" CACHE PATH
    "the catenae checkout the sketch is built on: this one, or a copy with a part's patch applied")
if(NOT EXISTS "${SKETCH_CATENAE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "SKETCH_CATENAE_ROOT names no catenae checkout (got '${SKETCH_CATENAE_ROOT}')")
endif()
option(SKETCH_STRICT "Hold the sketch to catenae's own warning sets, as errors" OFF)

# The standard and the flags, as catenae's own build has them and as tests/consumer sets them: strict
# C++17, no exceptions and no RTTI anywhere, the test framework included.
set(CATENAE_CXX_STANDARD 17 CACHE STRING "C++ standard: 17, 20 or 23")
set(CMAKE_CXX_STANDARD ${CATENAE_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")

# catenae, with its test support; its battery, its examples and its bench are not built.
set(CATENAE_TEST_SUPPORT ON)
set(CATENAE_WERROR ${SKETCH_STRICT})
add_subdirectory("${SKETCH_CATENAE_ROOT}" catenae)
enable_testing()
find_package(Python3 COMPONENTS Interpreter REQUIRED)

# Whether the board's FPU has double precision (the M55's), where a double operation is an
# instruction and the link-stage gate cannot see it: bench/CMakeLists.txt's own question.
if(CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm")
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("
#if !(defined(__ARM_FP) && (__ARM_FP & 8))
#error double is software here
#endif
int main() { return 0; }" SKETCH_HARDWARE_DOUBLE)
endif()

# What every target of the sketch is compiled with beside catenae's flags: the three sets a sketch
# must be clean under, as errors. catenae's stricter sets are on too (catenae_add_test_image links
# them) and only warn, unless SKETCH_STRICT.
add_library(sketch_warnings INTERFACE)
target_compile_options(sketch_warnings INTERFACE
    "$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic;-Werror=all;-Werror=extra;-Werror=pedantic>")

# The sketch's headers and its compiled functions. The library is built with contraction off, as
# catenae's compiled core is.
add_library(sketch STATIC src/nodes.cpp)
target_include_directories(sketch PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(sketch PUBLIC catenae::catenae PRIVATE sketch_warnings catenae::contraction)

function(_sketch_part part target)
    if(NOT TARGET sketch_part_${part})
        add_custom_target(sketch_part_${part})
    endif()
    add_dependencies(sketch_part_${part} ${target})
endfunction()

function(_sketch_absolute out)
    set(_paths)
    foreach(_source IN LISTS ARGN)
        get_filename_component(_path "${_source}" ABSOLUTE BASE_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
        list(APPEND _paths "${_path}")
    endforeach()
    set(${out} "${_paths}" PARENT_SCOPE)
endfunction()

function(sketch_add_sources)
    _sketch_absolute(_sources ${ARGN})
    target_sources(sketch PRIVATE ${_sources})
endfunction()

function(sketch_add_tests part)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "TIMEOUT;EMULATED_TIMEOUT" "SOURCES")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_SOURCES)
        message(FATAL_ERROR "sketch_add_tests(${part} SOURCES <src>... [TIMEOUT <s>] [EMULATED_TIMEOUT <s>])")
    endif()
    set(_limits)
    if(arg_TIMEOUT)
        list(APPEND _limits TIMEOUT ${arg_TIMEOUT})
    endif()
    if(arg_EMULATED_TIMEOUT)
        list(APPEND _limits EMULATED_TIMEOUT ${arg_EMULATED_TIMEOUT})
    endif()
    catenae_add_test_image(sketch_${part}_tests SOURCES ${arg_SOURCES} LABELS ${part} TEST_PREFIX ${part}.
                           NOT_ON_SITE ${_limits})
    target_link_libraries(sketch_${part}_tests PRIVATE sketch sketch_warnings)
    target_include_directories(sketch_${part}_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    _sketch_part(${part} sketch_${part}_tests)
endfunction()

function(sketch_add_program part name)
    cmake_parse_arguments(PARSE_ARGV 2 arg "RUN" "" "SOURCES;DEFINITIONS")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_SOURCES)
        message(FATAL_ERROR "sketch_add_program(${part} ${name} SOURCES <src>... [DEFINITIONS <def>...] [RUN])")
    endif()
    add_executable(sketch_${part}_${name} ${arg_SOURCES})
    target_compile_definitions(sketch_${part}_${name} PRIVATE ${arg_DEFINITIONS})
    target_include_directories(sketch_${part}_${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(sketch_${part}_${name} PRIVATE sketch sketch_warnings catenae::catenae catenae::trap_handler
                                                         catenae::contraction)
    _sketch_part(${part} sketch_${part}_${name})
    if(arg_RUN AND NOT CMAKE_CROSSCOMPILING)
        add_test(NAME ${part}.${name} COMMAND sketch_${part}_${name})
        set_tests_properties(${part}.${name} PROPERTIES LABELS ${part})
    endif()
endfunction()

# On an Arm board, catenae's link-stage gate (scripts/link_gate.py) over a program: it passes where
# the image links no software double and no double routine of the maths library. EXPECT_REFUSAL is
# the other way round, an image the gate must refuse, and is left out where the board's FPU has
# double precision (the M55), which the gate cannot see. A gated program prints nothing: the C
# library's printf links software double of its own.
function(sketch_add_link_gate part name)
    cmake_parse_arguments(PARSE_ARGV 2 arg "EXPECT_REFUSAL" "" "")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "sketch_add_link_gate(${part} ${name} [EXPECT_REFUSAL])")
    endif()
    if(NOT (CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm"))
        return()
    endif()
    set(_refusal)
    if(arg_EXPECT_REFUSAL)
        if(SKETCH_HARDWARE_DOUBLE)
            return()
        endif()
        set(_refusal --expect-refusal)
    endif()
    add_test(NAME ${part}.link_gate.${name}
             COMMAND ${Python3_EXECUTABLE} "${SKETCH_CATENAE_ROOT}/scripts/link_gate.py" ${_refusal}
                     $<TARGET_FILE:sketch_${part}_${name}>)
    set_tests_properties(${part}.link_gate.${name} PROPERTIES LABELS ${part})
endfunction()

# A workload is counted by catenae's scripts/icount.py under the prefix sketch_icount_ (README.md),
# so each prints the ratchet's DONE line, defines catenae_host_counted() and, for a name that
# starts callmax_, brackets its calls with tools/probe/call_marker.h's markers. It is built at the
# compiler's default contraction, as bench/CMakeLists.txt builds a header stage's workload, and
# a part's workloads are in <tree>/icount/<part>, where count.sh counts them.
function(sketch_add_workload part name)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "SOURCES;DEFINITIONS")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_SOURCES)
        message(FATAL_ERROR "sketch_add_workload(${part} ${name} SOURCES <src>... [DEFINITIONS <def>...])")
    endif()
    add_executable(sketch_icount_${name} ${arg_SOURCES})
    target_compile_definitions(sketch_icount_${name} PRIVATE ${arg_DEFINITIONS})
    target_include_directories(sketch_icount_${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                             "${SKETCH_CATENAE_ROOT}/tools/probe")
    target_link_libraries(sketch_icount_${name} PRIVATE sketch sketch_warnings catenae::catenae catenae::trap_handler)
    set_target_properties(sketch_icount_${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/icount/${part}")
    _sketch_part(${part} sketch_icount_${name})
endfunction()

# The parts. SKETCH_PARTS names the ones to configure, and every directory beside this file that
# holds a CMakeLists.txt, but bench/, is configured when it is empty. build.sh names the parts it was asked for,
# so a part that is half written does not stop another's build. A part that needs another's
# sources or targets says so first, with sketch_requires(<part>...), and that part is configured
# with it.
set(SKETCH_PARTS "" CACHE STRING "the parts to configure; every part there is when empty")

function(sketch_requires)
    foreach(_part IN LISTS ARGN)
        get_property(_done GLOBAL PROPERTY SKETCH_PART_${_part})
        if(_done)
            continue()
        endif()
        if(NOT EXISTS "${PROJECT_SOURCE_DIR}/${_part}/CMakeLists.txt")
            message(FATAL_ERROR "sketch: no part '${_part}' (no ${_part}/CMakeLists.txt)")
        endif()
        set_property(GLOBAL PROPERTY SKETCH_PART_${_part} ON)
        set_property(GLOBAL APPEND PROPERTY SKETCH_PARTS_CONFIGURED ${_part})
        add_subdirectory("${PROJECT_SOURCE_DIR}/${_part}" "${PROJECT_BINARY_DIR}/${_part}")
    endforeach()
endfunction()

set(_sketch_parts ${SKETCH_PARTS})
if(NOT _sketch_parts)
    file(GLOB _sketch_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
         "${CMAKE_CURRENT_SOURCE_DIR}/*/CMakeLists.txt")
    list(SORT _sketch_files)
    list(REMOVE_ITEM _sketch_files bench/CMakeLists.txt) # built inside a copy of catenae (bench/run.sh)
    foreach(_file IN LISTS _sketch_files)
        get_filename_component(_part "${_file}" DIRECTORY)
        list(APPEND _sketch_parts "${_part}")
    endforeach()
endif()
sketch_requires(${_sketch_parts})
get_property(_sketch_names GLOBAL PROPERTY SKETCH_PARTS_CONFIGURED)
string(REPLACE ";" " " _sketch_names "${_sketch_names}")
message(STATUS "sketch: parts: ${_sketch_names}")
