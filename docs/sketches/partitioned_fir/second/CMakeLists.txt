# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/second): the revised partitioned convolution's checks on
# a host, and the workloads it is counted by on a host and on the Cortex-M boards, built over a
# build tree of the library (README.md says how). Not part of catenae's build.
#
# PFIR2_CATENAE_BUILD names a build tree of the checkout that holds libcatenae.a, its generated
# header (generated/include, or PFIR2_CATENAE_GENERATED) and GoogleTest's sources: that library is
# linked, and nothing of catenae's is built again but the handler and GoogleTest. The check level
# is the level that library was built at.
cmake_minimum_required(VERSION 3.20)
project(partitioned_fir_sketch2 LANGUAGES C CXX)

set(PFIR2_CATENAE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../.." CACHE PATH "a checkout of catenae")
set(PFIR2_CATENAE_BUILD "${PFIR2_CATENAE_ROOT}/build" CACHE PATH "a build tree of it that holds libcatenae.a")
set(PFIR2_CATENAE_GENERATED "" CACHE PATH "where that tree's catenae/config.h is; default generated/include")
set(PFIR2_GTEST_SOURCE "" CACHE PATH "GoogleTest's sources, v1.14.0; default the build tree's")
get_filename_component(PFIR2_CATENAE_ROOT "${PFIR2_CATENAE_ROOT}" ABSOLUTE)
if(NOT EXISTS "${PFIR2_CATENAE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "PFIR2_CATENAE_ROOT names no catenae checkout (got '${PFIR2_CATENAE_ROOT}')")
endif()
if(NOT EXISTS "${PFIR2_CATENAE_BUILD}/libcatenae.a")
    message(FATAL_ERROR "PFIR2_CATENAE_BUILD holds no libcatenae.a (got '${PFIR2_CATENAE_BUILD}')")
endif()
if(NOT PFIR2_CATENAE_GENERATED)
    set(PFIR2_CATENAE_GENERATED "${PFIR2_CATENAE_BUILD}/generated/include")
endif()
if(NOT PFIR2_GTEST_SOURCE)
    set(PFIR2_GTEST_SOURCE "${PFIR2_CATENAE_BUILD}/_deps/googletest-src")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")

add_library(pfir2_core STATIC IMPORTED)
set_target_properties(pfir2_core PROPERTIES IMPORTED_LOCATION "${PFIR2_CATENAE_BUILD}/libcatenae.a")
target_include_directories(pfir2_core INTERFACE "${PFIR2_CATENAE_ROOT}/include" "${PFIR2_CATENAE_GENERATED}")
add_library(pfir2_handler STATIC "${PFIR2_CATENAE_ROOT}/src/handler/trap.cpp")
target_link_libraries(pfir2_handler PRIVATE pfir2_core)
if(NOT CMAKE_CROSSCOMPILING) # the host's checks have GoogleTest's harness; a board has the counted workloads alone
    add_library(pfir2_gtest STATIC EXCLUDE_FROM_ALL "${PFIR2_GTEST_SOURCE}/googletest/src/gtest-all.cc")
    target_include_directories(pfir2_gtest SYSTEM PUBLIC "${PFIR2_GTEST_SOURCE}/googletest/include"
                                           PRIVATE "${PFIR2_GTEST_SOURCE}/googletest")
    find_package(Threads REQUIRED)
    target_link_libraries(pfir2_gtest PUBLIC Threads::Threads)
endif()

# Both sketches' kernels are sources of each program, so each compiles them under its own flags:
# with contraction off, as the library's core is built. The first sketch's header and kernel are
# compiled in beside the revised ones (measure2's section A).
set(PFIR2_FIRST "${CMAKE_CURRENT_LIST_DIR}/.." CACHE PATH "the first sketch's directory")
set(PFIR2_KERNELS "${CMAKE_CURRENT_LIST_DIR}/partitioned_fir_kernel2.cpp" "${PFIR2_FIRST}/partitioned_fir_kernel.cpp")

if(NOT CMAKE_CROSSCOMPILING)
    # pfir2_program(name [SANITIZED] [STEPPED]): measure2.cpp as a program.
    function(pfir2_program name)
        cmake_parse_arguments(PARSE_ARGV 1 arg "SANITIZED;STEPPED" "" "")
        add_executable(${name} measure2.cpp ${PFIR2_KERNELS})
        target_include_directories(${name} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${PFIR2_FIRST}"
                                                   "${PFIR2_CATENAE_ROOT}/tests/support")
        target_link_libraries(${name} PRIVATE pfir2_core pfir2_gtest pfir2_handler)
        target_compile_options(${name} PRIVATE -ffp-contract=off)
        if(arg_STEPPED)
            target_compile_definitions(${name} PRIVATE SKETCH2_SHARE_STEPPED=1)
        endif()
        if(arg_SANITIZED)
            target_compile_options(${name} PRIVATE -g -fsanitize=address,undefined -fno-sanitize-recover=all)
            target_link_options(${name} PRIVATE -fsanitize=address,undefined)
        endif()
    endfunction()

    pfir2_program(measure2)                 # the eight sections
    pfir2_program(measure2_stepped STEPPED) # the same, the stage's share stepped and never divided
    # Under the address and undefined-behaviour sanitizers, where the compiler has their runtime.
    option(PFIR2_SANITIZED "build measure2_san" ON)
    if(PFIR2_SANITIZED)
        pfir2_program(measure2_san SANITIZED)
    endif()

    # A state that is not bound, under a handler of the program's own that prints the failed check's
    # code: what the audit level's checks say (PFIR2_CATENAE_BUILD an audit tree), and what the
    # boundary level does not.
    add_executable(unbound unbound.cpp ${PFIR2_KERNELS})
    target_include_directories(unbound PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${PFIR2_FIRST}")
    target_link_libraries(unbound PRIVATE pfir2_core)
    target_compile_options(unbound PRIVATE -ffp-contract=off)
endif()


# The counted workloads, one image each (pfir2_main.cpp says what each is), built as the first
# sketch builds its own (../CMakeLists.txt) and as bench/CMakeLists.txt builds a workload: the image
# at the compiler's default fp contraction, and the stage's kernel, which a library would hold in
# its compiled core, with contraction off as that core is built. Each is
# catenae_icount_callmax_<name>, the ratchet's prefix for a workload counted a call at a time, so
# the first sketch's count.py counts a tree of them. Cross-compiled (a toolchain file of the
# checkout's cmake/, PFIR2_CATENAE_BUILD the directory of a cross tree that holds libcatenae.a and
# generated/include), they are all that is built.
add_library(pfir2_kernel OBJECT "${CMAKE_CURRENT_LIST_DIR}/partitioned_fir_kernel2.cpp")
target_include_directories(pfir2_kernel PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(pfir2_kernel PRIVATE pfir2_core)
target_compile_options(pfir2_kernel PRIVATE -ffp-contract=off)

# On a board, the bytes the tree's linker script gives data, less the 64 KB it keeps for the stack
# (platform/*.ld); a workload whose tables, ring and taps pass them, with 64 KB for the rest, has
# its tables and ring placed by the first sketch's linker fragment in memory that script leaves
# unused (PFIR2_BIG; ../pfir_big_<board>.ld). 0: a host, with no limit.
set(_pfir2_data_bytes 0)
set(_pfir2_fragment "")
if(CMAKE_SYSTEM_NAME STREQUAL "Generic")
    if(CMAKE_TOOLCHAIN_FILE MATCHES "m55")
        set(_pfir2_data_bytes 2097152)
        set(_pfir2_fragment "${PFIR2_FIRST}/pfir_big_an547.ld")
    elseif(CMAKE_TOOLCHAIN_FILE MATCHES "m33")
        set(_pfir2_data_bytes 4128768)
        set(_pfir2_fragment "${PFIR2_FIRST}/pfir_big_an505.ld")
    else()
        set(_pfir2_data_bytes 4128768)
        set(_pfir2_fragment "${PFIR2_FIRST}/pfir_big_an386.ld")
    endif()
endif()

# pfir2_workload(name hop taps channels [DESIGN] [CALL frames] [SPREAD frames] [EXCHANGE 0|1]
#                [SET callback] [DESIGNER 0|1] [VERIFY])
# DESIGN: a call is one design of a mono response. VERIFY (a host): the program is `name`, counts
# nothing, and prints how its values stand to two stages that each ran one design alone.
function(pfir2_workload name hop taps channels)
    cmake_parse_arguments(PARSE_ARGV 4 arg "DESIGN;VERIFY" "CALL;SPREAD;EXCHANGE;SET;DESIGNER" "")
    foreach(_option CALL SPREAD EXCHANGE SET DESIGNER)
        if(NOT DEFINED arg_${_option})
            set(arg_${_option} 0)
        endif()
    endforeach()
    if(arg_CALL EQUAL 0)
        set(arg_CALL 64)
    endif()
    set(_kind 0)
    if(arg_DESIGN)
        set(_kind 1)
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
    if(arg_DESIGN)
        set(_bytes ${_spectrum})
    else()
        math(EXPR _bytes "(${_tables} * ${channels} * ${channels} + ${channels}) * ${_spectrum}")
    endif()
    math(EXPR _needs "${_bytes} + (${taps} + 2991) * 4 + 65536")
    set(_big 0)
    if(_pfir2_data_bytes GREATER 0 AND _needs GREATER _pfir2_data_bytes)
        set(_big 1)
    endif()
    add_executable(${_target} pfir2_main.cpp $<TARGET_OBJECTS:pfir2_kernel>)
    target_compile_definitions(${_target} PRIVATE PFIR2_KIND=${_kind} PFIR2_HOP=${hop} PFIR2_TAPS=${taps}
                                                  PFIR2_CH=${channels} PFIR2_CALL=${arg_CALL}
                                                  PFIR2_SPREAD=${arg_SPREAD} PFIR2_EXCHANGE=${arg_EXCHANGE}
                                                  PFIR2_SET=${arg_SET} PFIR2_DESIGNER=${arg_DESIGNER}
                                                  PFIR2_BIG=${_big} PFIR2_VERIFY=${_verify})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${PFIR2_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE pfir2_core pfir2_handler)
    if(arg_VERIFY)
        target_compile_options(${_target} PRIVATE -ffp-contract=off) # the fade it compares with is its own
    endif()
    if(_big)
        # Through -Wl the fragment reaches ld ahead of the tree's script, which the driver passes
        # last: ld inserts what a script holds before its INSERT, and finds .bss only in a later one.
        target_link_options(${_target} PRIVATE "-Wl,-T,${_pfir2_fragment}")
    endif()
endfunction()

# One path and true stereo, at hops of 128 and 512, their responses 0.5 and 2 s at 48 kHz, in
# callbacks of 64 frames. `last` is the callback that completes a hop, `less` the hop less a
# callback, `step` and `fade` the stage's Exchange.
#   <shape>                     step, the work on the completing call (the first sketch's row)
#   <shape>_spread              step, spread over the hop less a callback (the first sketch's row)
#   <shape>_prop                step, spread over the hop: the proportional rule
#   <shape>_fade                fade, no design ever set; and _fade_spread, _fade_prop
#   <shape>_step_set1           step, a design set before each hop's first callback
#   <shape>_step_spread_set1    the same, spread; _step_spread_setlast: set before the completing one
#   <shape>_fade_set1           fade, a design set before each hop's first callback
#   <shape>_fade_spread_set1    the same, spread; _fade_spread_setlast: set before the completing one
#   <shape>_fade_prop_set1      fade, spread over the hop; _fade_prop_setlast
#   <shape>_step_spread_set4    hop 512 alone: step and fade, spread, a design set before callback 4
#   <shape>_fade_spread_set4    of the hop's 8
foreach(_hop IN ITEMS 128 512)
    math(EXPR _less "${_hop} - 64")
    math(EXPR _last "${_hop} / 64")
    foreach(_length IN ITEMS 0s5:24000 2s:96000)
        string(REPLACE ":" ";" _parts "${_length}")
        list(GET _parts 0 _lname)
        list(GET _parts 1 _taps)
        foreach(_shape IN ITEMS mono:1 stereo:2)
            string(REPLACE ":" ";" _parts "${_shape}")
            list(GET _parts 0 _sname)
            list(GET _parts 1 _ch)
            set(_base ${_sname}_${_hop}_${_lname})
            pfir2_workload(${_base} ${_hop} ${_taps} ${_ch})
            pfir2_workload(${_base}_spread ${_hop} ${_taps} ${_ch} SPREAD ${_less})
            pfir2_workload(${_base}_prop ${_hop} ${_taps} ${_ch} SPREAD ${_hop})
            pfir2_workload(${_base}_fade ${_hop} ${_taps} ${_ch} EXCHANGE 1)
            pfir2_workload(${_base}_fade_spread ${_hop} ${_taps} ${_ch} EXCHANGE 1 SPREAD ${_less})
            pfir2_workload(${_base}_fade_prop ${_hop} ${_taps} ${_ch} EXCHANGE 1 SPREAD ${_hop})
            pfir2_workload(${_base}_step_set1 ${_hop} ${_taps} ${_ch} SET 1)
            pfir2_workload(${_base}_step_spread_set1 ${_hop} ${_taps} ${_ch} SPREAD ${_less} SET 1)
            pfir2_workload(${_base}_step_spread_setlast ${_hop} ${_taps} ${_ch} SPREAD ${_less} SET ${_last})
            pfir2_workload(${_base}_fade_set1 ${_hop} ${_taps} ${_ch} EXCHANGE 1 SET 1)
            pfir2_workload(${_base}_fade_spread_set1 ${_hop} ${_taps} ${_ch} EXCHANGE 1 SPREAD ${_less} SET 1)
            pfir2_workload(${_base}_fade_spread_setlast ${_hop} ${_taps} ${_ch} EXCHANGE 1 SPREAD ${_less}
                           SET ${_last})
            pfir2_workload(${_base}_fade_prop_set1 ${_hop} ${_taps} ${_ch} EXCHANGE 1 SPREAD ${_hop} SET 1)
            pfir2_workload(${_base}_fade_prop_setlast ${_hop} ${_taps} ${_ch} EXCHANGE 1 SPREAD ${_hop}
                           SET ${_last})
            if(_hop EQUAL 512) # a design that arrives in the hop's middle: before callback 4 of 8
                pfir2_workload(${_base}_step_spread_set4 ${_hop} ${_taps} ${_ch} SPREAD ${_less} SET 4)
                pfir2_workload(${_base}_fade_spread_set4 ${_hop} ${_taps} ${_ch} EXCHANGE 1 SPREAD ${_less} SET 4)
            endif()
        endforeach()
    endforeach()
    # The designer, one path of 2 s: in the stage's own type, and the first sketch's, in double.
    pfir2_workload(design_own_${_hop}_2s ${_hop} 96000 1 DESIGN DESIGNER 1)
    pfir2_workload(design_double_${_hop}_2s ${_hop} 96000 1 DESIGN DESIGNER 0)
    # The stage over a table the own-type designer made: other bits, the same work.
    pfir2_workload(mono_${_hop}_0s5_own ${_hop} 24000 1 DESIGNER 1)
endforeach()

# What the exchanged workloads write, checked on a host against two stages that each ran one of the
# two designs alone: 0.05 s, true stereo and one path.
if(NOT CMAKE_CROSSCOMPILING)
    set(_verify "")
    foreach(_hop IN ITEMS 128 512)
        math(EXPR _less "${_hop} - 64")
        math(EXPR _last "${_hop} / 64")
        foreach(_shape IN ITEMS mono:1 stereo:2)
            string(REPLACE ":" ";" _parts "${_shape}")
            list(GET _parts 0 _sname)
            list(GET _parts 1 _ch)
            set(_base pfir2_verify_${_sname}_${_hop})
            pfir2_workload(${_base}_spread ${_hop} 2400 ${_ch} SPREAD ${_less} VERIFY)
            pfir2_workload(${_base}_fade_prop ${_hop} 2400 ${_ch} EXCHANGE 1 SPREAD ${_hop} VERIFY)
            pfir2_workload(${_base}_step_set1 ${_hop} 2400 ${_ch} SET 1 VERIFY)
            pfir2_workload(${_base}_step_spread_set1 ${_hop} 2400 ${_ch} SPREAD ${_less} SET 1 VERIFY)
            pfir2_workload(${_base}_step_spread_setlast ${_hop} 2400 ${_ch} SPREAD ${_less} SET ${_last} VERIFY)
            pfir2_workload(${_base}_fade_set1 ${_hop} 2400 ${_ch} EXCHANGE 1 SET 1 VERIFY)
            pfir2_workload(${_base}_fade_spread_set1 ${_hop} 2400 ${_ch} EXCHANGE 1 SPREAD ${_less} SET 1 VERIFY)
            pfir2_workload(${_base}_fade_spread_setlast ${_hop} 2400 ${_ch} EXCHANGE 1 SPREAD ${_less}
                           SET ${_last} VERIFY)
            pfir2_workload(${_base}_fade_prop_set1 ${_hop} 2400 ${_ch} EXCHANGE 1 SPREAD ${_hop} SET 1 VERIFY)
            pfir2_workload(${_base}_fade_prop_setlast ${_hop} 2400 ${_ch} EXCHANGE 1 SPREAD ${_hop}
                           SET ${_last} VERIFY)
            list(APPEND _verify ${_base}_spread ${_base}_fade_prop ${_base}_step_set1 ${_base}_step_spread_set1
                                ${_base}_step_spread_setlast ${_base}_fade_set1 ${_base}_fade_spread_set1
                                ${_base}_fade_spread_setlast ${_base}_fade_prop_set1 ${_base}_fade_prop_setlast)
            if(_hop EQUAL 512)
                pfir2_workload(${_base}_step_spread_set4 ${_hop} 2400 ${_ch} SPREAD ${_less} SET 4 VERIFY)
                pfir2_workload(${_base}_fade_spread_set4 ${_hop} 2400 ${_ch} EXCHANGE 1 SPREAD ${_less} SET 4 VERIFY)
                list(APPEND _verify ${_base}_step_spread_set4 ${_base}_fade_spread_set4)
            endif()
        endforeach()
    endforeach()
    # `pfir2_verify` builds them.
    add_custom_target(pfir2_verify DEPENDS ${_verify})
endif()
