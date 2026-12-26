# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/exchange): the acknowledgement PLAN.md 6.3 words, as a
# type, and its evidence. Built over a checkout of the library (EXCHANGE_CATENAE_ROOT) and a build
# tree of it that holds the generated catenae/config.h (EXCHANGE_CATENAE_BUILD: its
# generated/include, or its catenae/generated/include where the tree is another sketch's). Nothing
# of the library is compiled or linked: the sketch reads catenae/mailbox.h and what it includes,
# which are headers alone. README.md says how. Not part of catenae's build.
cmake_minimum_required(VERSION 3.20)
project(exchange_sketch LANGUAGES C CXX)

set(EXCHANGE_CATENAE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." CACHE PATH "a checkout of catenae")
set(EXCHANGE_CATENAE_BUILD "" CACHE PATH "a build tree of that checkout, for its generated catenae/config.h")
get_filename_component(EXCHANGE_CATENAE_ROOT "${EXCHANGE_CATENAE_ROOT}" ABSOLUTE)
if(NOT EXISTS "${EXCHANGE_CATENAE_ROOT}/include/catenae/mailbox.h")
    message(FATAL_ERROR "EXCHANGE_CATENAE_ROOT names no catenae checkout (got '${EXCHANGE_CATENAE_ROOT}')")
endif()
set(_generated "")
foreach(_candidate IN ITEMS "${EXCHANGE_CATENAE_BUILD}/generated/include"
                            "${EXCHANGE_CATENAE_BUILD}/catenae/generated/include")
    if(EXISTS "${_candidate}/catenae/config.h")
        set(_generated "${_candidate}")
        break()
    endif()
endforeach()
if(NOT _generated)
    message(FATAL_ERROR "EXCHANGE_CATENAE_BUILD holds no generated catenae/config.h (got '${EXCHANGE_CATENAE_BUILD}')")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow>")

add_library(exchange_catenae INTERFACE)
target_include_directories(exchange_catenae INTERFACE "${EXCHANGE_CATENAE_ROOT}/include" "${_generated}"
                                                      "${CMAKE_CURRENT_LIST_DIR}")

if(CMAKE_CROSSCOMPILING)
    # The Cortex-M image: a timer interrupt one side and the main loop the other, each way round,
    # judged by the summary it prints under QEMU. And each mutant the threads program runs.
    foreach(_mutant IN ITEMS 0 1 2)
        if(_mutant EQUAL 0)
            set(_name exchange_interrupt)
        else()
            set(_name exchange_interrupt_mutant_${_mutant})
        endif()
        add_executable(${_name} exchange_interrupt.cpp)
        target_link_libraries(${_name} PRIVATE exchange_catenae)
        target_compile_definitions(${_name} PRIVATE EXCHANGE_SKETCH_MUTANT=${_mutant})
    endforeach()
    # The counted calls, one image an operation and a design's size (exchange_count.cpp), for the
    # ratchet's plugin; exchange_count.py runs them.
    foreach(_bytes IN ITEMS 16 64 256)
        foreach(_op RANGE 0 15)
            add_executable(exchange_count_${_bytes}_${_op} exchange_count.cpp)
            target_link_libraries(exchange_count_${_bytes}_${_op} PRIVATE exchange_catenae)
            target_include_directories(exchange_count_${_bytes}_${_op} PRIVATE "${EXCHANGE_CATENAE_ROOT}/tools/probe")
            target_compile_definitions(exchange_count_${_bytes}_${_op} PRIVATE EXCHANGE_COUNT_OP=${_op}
                                                                               EXCHANGE_COUNT_BYTES=${_bytes})
        endforeach()
    endforeach()
    return()
endif()

find_package(Threads REQUIRED)

# 1. The model: every interleaving, on one thread. And the same program's first section built
# against each of the header's mutants.
add_executable(exchange_model exchange_model.cpp)
target_link_libraries(exchange_model PRIVATE exchange_catenae)
foreach(_mutant IN ITEMS 1 2 3 5 6 7)
    add_executable(exchange_model_mutant_${_mutant} exchange_model.cpp)
    target_link_libraries(exchange_model_mutant_${_mutant} PRIVATE exchange_catenae)
    target_compile_definitions(exchange_model_mutant_${_mutant} PRIVATE EXCHANGE_SKETCH_MUTANT=${_mutant})
endforeach()

# 2. Two threads: plain, and under the thread sanitizer; and the mutants the threads run.
foreach(_mutant IN ITEMS 0 1 2 3 4 6)
    if(_mutant EQUAL 0)
        set(_suffix "")
    else()
        set(_suffix _mutant_${_mutant})
    endif()
    add_executable(exchange_threads${_suffix} exchange_threads.cpp)
    target_link_libraries(exchange_threads${_suffix} PRIVATE exchange_catenae Threads::Threads)
    target_compile_definitions(exchange_threads${_suffix} PRIVATE EXCHANGE_SKETCH_MUTANT=${_mutant})
    target_compile_options(exchange_threads${_suffix} PRIVATE -O2)

    add_executable(exchange_threads_tsan${_suffix} exchange_threads.cpp)
    target_link_libraries(exchange_threads_tsan${_suffix} PRIVATE exchange_catenae Threads::Threads)
    target_compile_definitions(exchange_threads_tsan${_suffix} PRIVATE EXCHANGE_SKETCH_MUTANT=${_mutant})
    target_compile_options(exchange_threads_tsan${_suffix} PRIVATE -O2 -g -fsanitize=thread)
    target_link_options(exchange_threads_tsan${_suffix} PRIVATE -fsanitize=thread)
endforeach()

# The exchange written for the purpose (exchange_reporting.h), between two threads.
add_executable(exchange_threads_reporting exchange_threads.cpp)
target_link_libraries(exchange_threads_reporting PRIVATE exchange_catenae Threads::Threads)
target_compile_definitions(exchange_threads_reporting PRIVATE EXCHANGE_REPORTING=1)
target_compile_options(exchange_threads_reporting PRIVATE -O2)
add_executable(exchange_threads_tsan_reporting exchange_threads.cpp)
target_link_libraries(exchange_threads_tsan_reporting PRIVATE exchange_catenae Threads::Threads)
target_compile_definitions(exchange_threads_tsan_reporting PRIVATE EXCHANGE_REPORTING=1)
target_compile_options(exchange_threads_tsan_reporting PRIVATE -O2 -g -fsanitize=thread)
target_link_options(exchange_threads_tsan_reporting PRIVATE -fsanitize=thread)

# What the type costs in bytes, and where a static one is placed.
add_executable(exchange_sizes exchange_sizes.cpp)
target_link_libraries(exchange_sizes PRIVATE exchange_catenae)
