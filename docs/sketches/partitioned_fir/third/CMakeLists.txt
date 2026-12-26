# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/third): the third header's checks on a host, the stage
# and the exchange's one call between two threads, and the workloads the stage is counted by on a
# host and on a Cortex-M board, built over a build tree of the library (README.md says how). Not
# part of catenae's build.
#
# THIRD_CATENAE_BUILD names a build tree of the checkout that holds libcatenae.a and its generated
# header (generated/include, or THIRD_CATENAE_GENERATED): that library is linked, and nothing of
# catenae's is built again but the handler. The check level is that library's.
cmake_minimum_required(VERSION 3.20)
project(partitioned_fir_sketch3 LANGUAGES C CXX)

set(THIRD_CATENAE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." CACHE PATH "a checkout of catenae")
set(THIRD_CATENAE_BUILD "${THIRD_CATENAE_ROOT}/build" CACHE PATH "a build tree of it that holds libcatenae.a")
set(THIRD_CATENAE_GENERATED "" CACHE PATH "where that tree's catenae/config.h is; default generated/include")
get_filename_component(THIRD_CATENAE_ROOT "${THIRD_CATENAE_ROOT}" ABSOLUTE)
if(NOT EXISTS "${THIRD_CATENAE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "THIRD_CATENAE_ROOT names no catenae checkout (got '${THIRD_CATENAE_ROOT}')")
endif()
if(NOT EXISTS "${THIRD_CATENAE_BUILD}/libcatenae.a")
    message(FATAL_ERROR "THIRD_CATENAE_BUILD holds no libcatenae.a (got '${THIRD_CATENAE_BUILD}')")
endif()
if(NOT THIRD_CATENAE_GENERATED)
    set(THIRD_CATENAE_GENERATED "${THIRD_CATENAE_BUILD}/generated/include")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")

# The second sketch's header and kernel, and the exchange as it stands: none is changed, and this
# directory's sources are read from where they are, or from THIRD_SOURCES (mutants3.sh's copies).
set(THIRD_SOURCES "${CMAKE_CURRENT_LIST_DIR}" CACHE PATH "this directory's sources")
set(THIRD_SECOND "${CMAKE_CURRENT_LIST_DIR}/../second" CACHE PATH "the second sketch's directory")
set(THIRD_EXCHANGE "${CMAKE_CURRENT_LIST_DIR}/../exchange" CACHE PATH "the exchange sketch's directory")
set(THIRD_FIRST "${CMAKE_CURRENT_LIST_DIR}/.." CACHE PATH "the first sketch's directory: its linker fragments")
set(THIRD_KERNEL "${THIRD_SECOND}/partitioned_fir_kernel2.cpp")

add_library(third_core STATIC IMPORTED)
set_target_properties(third_core PROPERTIES IMPORTED_LOCATION "${THIRD_CATENAE_BUILD}/libcatenae.a")
target_include_directories(third_core INTERFACE "${THIRD_CATENAE_ROOT}/include" "${THIRD_CATENAE_GENERATED}")
add_library(third_handler STATIC "${THIRD_CATENAE_ROOT}/src/handler/trap.cpp")
target_link_libraries(third_handler PRIVATE third_core)

if(NOT CMAKE_CROSSCOMPILING)
    find_package(Threads REQUIRED)
    option(THIRD_SANITIZED "build the sanitizers' programs" ON)
    set(_third_warnings -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

    # third_program(name source [SERIAL n] [CALLBACK n] [TSAN] [SAN] [OWN_KERNEL]): a host program
    # over the second sketch's kernel, which is a source of each so that a sanitizer sees the table
    # read (OWN_KERNEL: the program defines the kernel itself); contraction off, as the library's
    # core is built; the sketches' own headers are not a system's, and the warnings read them.
    function(third_program name source)
        cmake_parse_arguments(PARSE_ARGV 2 arg "TSAN;SAN;OWN_KERNEL" "SERIAL;CALLBACK" "")
        add_executable(${name} "${THIRD_SOURCES}/${source}")
        if(NOT arg_OWN_KERNEL)
            target_sources(${name} PRIVATE "${THIRD_KERNEL}")
        endif()
        target_link_libraries(${name} PRIVATE third_core third_handler Threads::Threads)
        target_include_directories(${name} PRIVATE "${THIRD_SOURCES}" "${THIRD_SECOND}" "${THIRD_EXCHANGE}")
        target_compile_options(${name} PRIVATE -ffp-contract=off ${_third_warnings})
        if(DEFINED arg_SERIAL)
            target_compile_definitions(${name} PRIVATE SKETCH3_SERIAL=${arg_SERIAL})
        endif()
        if(DEFINED arg_CALLBACK)
            target_compile_definitions(${name} PRIVATE THIRD_CALLBACK=${arg_CALLBACK})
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

    # (A) The stage: measure3's five sections, with no serial (the header as proposed), and with
    # the serial compiled in both ways, which is section 3's experiment.
    third_program(measure3 measure3.cpp)
    third_program(measure3_serial1 measure3.cpp SERIAL 1)
    third_program(measure3_serial2 measure3.cpp SERIAL 2)
    # The terms a callback sums through an exchange: the kernel copied with a count; and with the
    # serial compiled in, which is what the serial costs a callback.
    third_program(terms3 terms3.cpp OWN_KERNEL)
    third_program(terms3_serial1 terms3.cpp OWN_KERNEL SERIAL 1)
    third_program(terms3_serial2 terms3.cpp OWN_KERNEL SERIAL 2)

    # (B) Two threads and the replay over the exchange's one call: the member (0) and the function
    # (1), and the callback's other forms (callbacks3.h), each plain and under the thread sanitizer.
    third_program(two_threads3 two_threads3.cpp)
    foreach(_form IN ITEMS 1 2 3 4 5 6 7)
        third_program(two_threads3_form_${_form} two_threads3.cpp CALLBACK ${_form})
    endforeach()
    if(THIRD_SANITIZED)
        third_program(measure3_san measure3.cpp SAN)
        third_program(two_threads3_san two_threads3.cpp SAN)
        third_program(two_threads3_tsan two_threads3.cpp TSAN)
        foreach(_form IN ITEMS 1 2 3 4 5 6 7)
            third_program(two_threads3_form_${_form}_tsan two_threads3.cpp CALLBACK ${_form} TSAN)
        endforeach()
    endif()
endif()


# The counted workloads, one image each (pfir3_main.cpp says what each is), built as the second
# sketch builds its own: the image at the compiler's default fp contraction, and the stage's
# kernel, which a library would hold in its compiled core, with contraction off as that core is
# built. Each is catenae_icount_callmax_<name>, the ratchet's prefix for a workload counted a call
# at a time, so the first sketch's count.py counts a tree of them. Cross-compiled (a toolchain
# file of the checkout's cmake/, THIRD_CATENAE_BUILD the directory of a cross tree that holds
# libcatenae.a and generated/include), they are all that is built.
add_library(third_kernel OBJECT "${THIRD_KERNEL}")
target_include_directories(third_kernel PRIVATE "${THIRD_SECOND}")
target_link_libraries(third_kernel PRIVATE third_core)
target_compile_options(third_kernel PRIVATE -ffp-contract=off)

# On a board, the bytes the tree's linker script gives data, less the 64 KB it keeps for the stack;
# a workload whose tables, ring and taps pass them has its tables and ring placed by the first
# sketch's linker fragment (PFIR3_BIG). 0: a host, with no limit.
set(_third_data_bytes 0)
set(_third_fragment "")
if(CMAKE_SYSTEM_NAME STREQUAL "Generic")
    if(CMAKE_TOOLCHAIN_FILE MATCHES "m55")
        set(_third_data_bytes 2097152)
        set(_third_fragment "${THIRD_FIRST}/pfir_big_an547.ld")
    elseif(CMAKE_TOOLCHAIN_FILE MATCHES "m33")
        set(_third_data_bytes 4128768)
        set(_third_fragment "${THIRD_FIRST}/pfir_big_an505.ld")
    else()
        set(_third_data_bytes 4128768)
        set(_third_fragment "${THIRD_FIRST}/pfir_big_an386.ld")
    endif()
endif()

# pfir3_workload(name hop taps channels [CALL frames] [SPREAD frames] [CHANGE 0|1] [SET callback]
#                [VERIFY])
# VERIFY (a host): the program is `name`, counts nothing, and prints how its values stand to two
# stages that each ran one design alone.
function(pfir3_workload name hop taps channels)
    cmake_parse_arguments(PARSE_ARGV 4 arg "VERIFY" "CALL;SPREAD;CHANGE;SET" "")
    foreach(_option CALL SPREAD CHANGE SET)
        if(NOT DEFINED arg_${_option})
            set(arg_${_option} 0)
        endif()
    endforeach()
    if(arg_CALL EQUAL 0)
        set(arg_CALL 64)
    endif()
    set(_verify 0)
    set(_target catenae_icount_callmax_${name})
    if(arg_VERIFY)
        set(_verify 1)
        set(_target ${name})
    endif()
    # The bytes of the tables and the ring: 8 a bin in float, Hop + 1 bins a spectrum; two tables
    # where a design is set.
    math(EXPR _partitions "(${taps} + ${hop} - 1) / ${hop}")
    math(EXPR _spectrum "${_partitions} * (${hop} + 1) * 8")
    set(_tables 1)
    if(arg_SET GREATER 0)
        set(_tables 2)
    endif()
    math(EXPR _bytes "(${_tables} * ${channels} * ${channels} + ${channels}) * ${_spectrum}")
    math(EXPR _needs "${_bytes} + (${taps} + 2991) * 4 + 65536")
    set(_big 0)
    if(_third_data_bytes GREATER 0 AND _needs GREATER _third_data_bytes)
        set(_big 1)
    endif()
    add_executable(${_target} "${THIRD_SOURCES}/pfir3_main.cpp" $<TARGET_OBJECTS:third_kernel>)
    target_compile_definitions(${_target} PRIVATE PFIR3_HOP=${hop} PFIR3_TAPS=${taps} PFIR3_CH=${channels}
                                                  PFIR3_CALL=${arg_CALL} PFIR3_SPREAD=${arg_SPREAD}
                                                  PFIR3_CHANGE=${arg_CHANGE} PFIR3_SET=${arg_SET}
                                                  PFIR3_BIG=${_big} PFIR3_VERIFY=${_verify})
    target_include_directories(${_target} PRIVATE "${THIRD_SOURCES}" "${THIRD_SECOND}"
                                                  "${THIRD_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE third_core third_handler)
    if(arg_VERIFY)
        target_compile_options(${_target} PRIVATE -ffp-contract=off) # the fade it compares with is its own
    endif()
    if(_big)
        target_link_options(${_target} PRIVATE "-Wl,-T,${_third_fragment}")
    endif()
endfunction()

# One path and true stereo at a hop of 512, their responses 0.5 s at 48 kHz, in callbacks of 64
# frames, the older terms spread over the hop less a callback (448): the second sketch's names, so
# its record's rows stand beside these.
#   <shape>_spread               step, no design set
#   <shape>_fade_spread          fade, no design set
#   <shape>_step_spread_set1     step, a design set before a hop's first callback; _fade_spread_set1
#   <shape>_step_spread_set4     step, a design set before callback 4 of a hop's 8; _fade_spread_set4
#   <shape>_step_spread_setlast  step, a design set before the completing callback; _fade_spread_setlast
set(_third_hop 512)
math(EXPR _third_less "${_third_hop} - 64")
math(EXPR _third_last "${_third_hop} / 64")
set(_third_variants "spread:0:0" "fade_spread:1:0" "step_spread_set1:0:1" "fade_spread_set1:1:1"
                    "step_spread_set4:0:4" "fade_spread_set4:1:4" "step_spread_setlast:0:${_third_last}"
                    "fade_spread_setlast:1:${_third_last}")
set(_third_verify "")
foreach(_shape IN ITEMS mono:1 stereo:2)
    string(REPLACE ":" ";" _parts "${_shape}")
    list(GET _parts 0 _sname)
    list(GET _parts 1 _ch)
    foreach(_variant IN LISTS _third_variants)
        string(REPLACE ":" ";" _parts "${_variant}")
        list(GET _parts 0 _vname)
        list(GET _parts 1 _change)
        list(GET _parts 2 _set)
        pfir3_workload(${_sname}_${_third_hop}_0s5_${_vname} ${_third_hop} 24000 ${_ch} SPREAD ${_third_less}
                       CHANGE ${_change} SET ${_set})
        if(NOT CMAKE_CROSSCOMPILING) # what the workload writes, checked: 0.05 s
            pfir3_workload(pfir3_verify_${_sname}_${_vname} ${_third_hop} 2400 ${_ch} SPREAD ${_third_less}
                           CHANGE ${_change} SET ${_set} VERIFY)
            list(APPEND _third_verify pfir3_verify_${_sname}_${_vname})
        endif()
    endforeach()
endforeach()
if(NOT CMAKE_CROSSCOMPILING)
    add_custom_target(pfir3_verify DEPENDS ${_third_verify}) # builds them
endif()
