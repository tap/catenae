# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/together): the revised stage (../second) and the exchange
# (../exchange) put together as a host would, built over a build tree of the library (README.md
# says how). Not part of catenae's build.
#
# TOGETHER_CATENAE_BUILD names a build tree of the checkout that holds libcatenae.a and its
# generated header (generated/include, or TOGETHER_CATENAE_GENERATED): that library is linked, and
# nothing of catenae's is built again but the handler. The check level is that library's.
cmake_minimum_required(VERSION 3.20)
project(partitioned_fir_together LANGUAGES C CXX)

set(TOGETHER_CATENAE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." CACHE PATH "a checkout of catenae")
set(TOGETHER_CATENAE_BUILD "${TOGETHER_CATENAE_ROOT}/build" CACHE PATH "a build tree of it that holds libcatenae.a")
set(TOGETHER_CATENAE_GENERATED "" CACHE PATH "where that tree's catenae/config.h is; default generated/include")
get_filename_component(TOGETHER_CATENAE_ROOT "${TOGETHER_CATENAE_ROOT}" ABSOLUTE)
if(NOT EXISTS "${TOGETHER_CATENAE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "TOGETHER_CATENAE_ROOT names no catenae checkout (got '${TOGETHER_CATENAE_ROOT}')")
endif()
if(NOT EXISTS "${TOGETHER_CATENAE_BUILD}/libcatenae.a")
    message(FATAL_ERROR "TOGETHER_CATENAE_BUILD holds no libcatenae.a (got '${TOGETHER_CATENAE_BUILD}')")
endif()
if(NOT TOGETHER_CATENAE_GENERATED)
    set(TOGETHER_CATENAE_GENERATED "${TOGETHER_CATENAE_BUILD}/generated/include")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti;-Wall;-Wextra;-Wpedantic;-Wconversion;-Wshadow>")

set(TOGETHER_SECOND "${CMAKE_CURRENT_LIST_DIR}/../second")
set(TOGETHER_EXCHANGE "${CMAKE_CURRENT_LIST_DIR}/../exchange")

add_library(together_core STATIC IMPORTED)
set_target_properties(together_core PROPERTIES IMPORTED_LOCATION "${TOGETHER_CATENAE_BUILD}/libcatenae.a")
target_include_directories(together_core INTERFACE "${TOGETHER_CATENAE_ROOT}/include" "${TOGETHER_CATENAE_GENERATED}")
add_library(together_handler STATIC "${TOGETHER_CATENAE_ROOT}/src/handler/trap.cpp")
target_link_libraries(together_handler PRIVATE together_core)
find_package(Threads REQUIRED)

# together_program(name source [CALLBACK n] [CONTROL n] [TSAN] [SAN] [OWN_HANDLER] [OWN_KERNEL]): a
# program over the revised stage's kernel, which is a source of each so that a sanitizer sees the
# table read (OWN_KERNEL: the program defines the kernel itself); contraction off, as the library's
# core is built.
function(together_program name source)
    cmake_parse_arguments(PARSE_ARGV 2 arg "TSAN;SAN;OWN_HANDLER;OWN_KERNEL" "CALLBACK;CONTROL" "")
    add_executable(${name} ${source})
    if(NOT arg_OWN_KERNEL)
        target_sources(${name} PRIVATE "${TOGETHER_SECOND}/partitioned_fir_kernel2.cpp")
    endif()
    target_link_libraries(${name} PRIVATE together_core Threads::Threads)
    # The sketches' own headers are not a system's: the warnings above read them.
    target_include_directories(${name} PRIVATE "${TOGETHER_SECOND}" "${TOGETHER_EXCHANGE}" "${CMAKE_CURRENT_LIST_DIR}")
    if(NOT arg_OWN_HANDLER)
        target_link_libraries(${name} PRIVATE together_handler)
    endif()
    target_compile_options(${name} PRIVATE -ffp-contract=off)
    if(arg_CALLBACK)
        target_compile_definitions(${name} PRIVATE TOGETHER_CALLBACK=${arg_CALLBACK})
    endif()
    if(arg_CONTROL)
        target_compile_definitions(${name} PRIVATE TOGETHER_CONTROL=${arg_CONTROL})
    endif()
    if(arg_TSAN)
        target_compile_options(${name} PRIVATE -g -fsanitize=thread)
        target_link_options(${name} PRIVATE -fsanitize=thread)
    endif()
    if(arg_SAN)
        target_compile_options(${name} PRIVATE -g -fsanitize=address,undefined -fno-sanitize-recover=all)
        target_link_options(${name} PRIVATE -fsanitize=address,undefined)
    endif()
endfunction()

# 1. Two threads and the replay: plain, under the thread sanitizer, and under the address and
# undefined-behaviour sanitizers; then the callback's other forms (callbacks.h): 1 and 2 are
# mistakes, 3 the question asked ahead of the run, 4 the take held to a hop's first callback; and
# the control side's mistake, the first design's table in a slot the bookkeeping believes free.
option(TOGETHER_SANITIZED "build the sanitizers' programs" ON)
together_program(two_threads two_threads.cpp)
together_program(two_threads_ahead two_threads.cpp CALLBACK 3)
together_program(two_threads_mistake_1 two_threads.cpp CALLBACK 1)
together_program(two_threads_mistake_2 two_threads.cpp CALLBACK 2)
together_program(two_threads_first_slot two_threads.cpp CONTROL 1)
together_program(two_threads_gated two_threads.cpp CALLBACK 4)
if(TOGETHER_SANITIZED)
    together_program(two_threads_tsan two_threads.cpp TSAN)
    together_program(two_threads_san two_threads.cpp SAN)
    together_program(two_threads_ahead_tsan two_threads.cpp CALLBACK 3 TSAN)
    together_program(two_threads_mistake_1_tsan two_threads.cpp CALLBACK 1 TSAN)
    together_program(two_threads_mistake_2_tsan two_threads.cpp CALLBACK 2 TSAN)
    together_program(two_threads_first_slot_tsan two_threads.cpp CONTROL 1 TSAN)
    together_program(two_threads_gated_tsan two_threads.cpp CALLBACK 4 TSAN)
endif()

# 2. In a chain: the stage inside steady with a gain ahead, a design given and the settled question
# asked through the chain. (refused.cpp, what the surface refuses, is compiled by refused.sh.)
together_program(in_chain in_chain.cpp)

# 3. Designs of different lengths in slots for the longest, and a response longer than the state
# was bound for; under a handler of its own, which prints the failed check's code.
together_program(lengths lengths.cpp OWN_HANDLER)

if(TOGETHER_SANITIZED)
    together_program(in_chain_san in_chain.cpp SAN)
    together_program(lengths_san lengths.cpp OWN_HANDLER SAN)
endif()

# 4. What the exchange does to a callback's work, in terms: the kernel copied with a count.
together_program(terms terms.cpp OWN_KERNEL)
together_program(terms_gated terms.cpp OWN_KERNEL CALLBACK 4)
