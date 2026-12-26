# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir): the partitioned convolution a design document will
# measure, built over a checkout of the library (PFIR_CATENAE_ROOT; README.md says how). Not part
# of catenae's build.
#
# The library is built here from the checkout, with its test support, as an outside project builds
# it (docs/contracts/outside.md); or, where PFIR_CATENAE_BUILD names a build tree of that checkout
# that holds libcatenae.a, its generated header and GoogleTest's sources, that library is linked
# and nothing of catenae's is built again but the handler and GoogleTest.
cmake_minimum_required(VERSION 3.20)
project(partitioned_fir_sketch LANGUAGES C CXX)

set(PFIR_CATENAE_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../.." CACHE PATH "a checkout of catenae")
set(PFIR_CATENAE_BUILD "" CACHE PATH "a build tree of that checkout whose libcatenae.a is linked")
get_filename_component(PFIR_CATENAE_ROOT "${PFIR_CATENAE_ROOT}" ABSOLUTE)
if(NOT EXISTS "${PFIR_CATENAE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "PFIR_CATENAE_ROOT names no catenae checkout (got '${PFIR_CATENAE_ROOT}')")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")

# pfir_library: the library alone. pfir_catenae: it with the generic harness's headers and
# GoogleTest, for the host's checks. PFIR_HANDLER: the handler, which each program links itself:
# the library's is an object library, whose object reaches only the target that names it.
add_library(pfir_library INTERFACE)
add_library(pfir_catenae INTERFACE)
if(PFIR_CATENAE_BUILD)
    if(NOT EXISTS "${PFIR_CATENAE_BUILD}/libcatenae.a")
        message(FATAL_ERROR "PFIR_CATENAE_BUILD holds no libcatenae.a (got '${PFIR_CATENAE_BUILD}')")
    endif()
    set(PFIR_GTEST_SOURCE "${PFIR_CATENAE_BUILD}/_deps/googletest-src" CACHE PATH "GoogleTest's sources, v1.14.0")
    add_library(pfir_core STATIC IMPORTED)
    set_target_properties(pfir_core PROPERTIES IMPORTED_LOCATION "${PFIR_CATENAE_BUILD}/libcatenae.a")
    target_include_directories(pfir_core INTERFACE "${PFIR_CATENAE_ROOT}/include"
                                                   "${PFIR_CATENAE_BUILD}/generated/include")
    add_library(pfir_handler STATIC "${PFIR_CATENAE_ROOT}/src/handler/trap.cpp")
    target_link_libraries(pfir_handler PRIVATE pfir_core)
    add_library(pfir_gtest STATIC EXCLUDE_FROM_ALL "${PFIR_GTEST_SOURCE}/googletest/src/gtest-all.cc")
    target_include_directories(pfir_gtest SYSTEM PUBLIC "${PFIR_GTEST_SOURCE}/googletest/include"
                                          PRIVATE "${PFIR_GTEST_SOURCE}/googletest")
    find_package(Threads REQUIRED)
    target_link_libraries(pfir_gtest PUBLIC Threads::Threads)
    target_link_libraries(pfir_library INTERFACE pfir_core)
    target_include_directories(pfir_catenae INTERFACE "${PFIR_CATENAE_ROOT}/tests/support")
    target_link_libraries(pfir_catenae INTERFACE pfir_core pfir_gtest)
    set(PFIR_HANDLER pfir_handler)
else()
    set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
    set(CATENAE_BUILD_CAPI OFF CACHE BOOL "" FORCE)
    if(CMAKE_CROSSCOMPILING) # the counted workloads alone: no harness, no GoogleTest
        set(CATENAE_TEST_SUPPORT OFF CACHE BOOL "" FORCE)
    else()
        set(CATENAE_TEST_SUPPORT ON CACHE BOOL "" FORCE)
    endif()
    add_subdirectory("${PFIR_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)
    target_link_libraries(pfir_library INTERFACE catenae::catenae)
    if(NOT CMAKE_CROSSCOMPILING)
        target_link_libraries(pfir_catenae INTERFACE catenae::catenae catenae::test_support)
    endif()
    set(PFIR_HANDLER catenae::trap_handler)
endif()

# The stage's compiled kernel, a source of each program below, so each compiles it under its own
# flags: with contraction off, as the library's core is built.
set(PFIR_KERNEL "${CMAKE_CURRENT_LIST_DIR}/partitioned_fir_kernel.cpp")

# The host's checks, with contraction off as the library's battery is built; and again under the
# address and undefined-behaviour sanitizers, where the compiler has them.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(measure measure.cpp "${PFIR_KERNEL}")
    target_include_directories(measure PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(measure PRIVATE pfir_catenae ${PFIR_HANDLER})
    target_compile_options(measure PRIVATE -ffp-contract=off)

    add_executable(measure_san measure.cpp "${PFIR_KERNEL}")
    target_include_directories(measure_san PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(measure_san PRIVATE pfir_catenae ${PFIR_HANDLER})
    target_compile_options(measure_san PRIVATE -ffp-contract=off -g -fsanitize=address,undefined
                                               -fno-sanitize-recover=all)
    target_link_options(measure_san PRIVATE -fsanitize=address,undefined)

    # A design that asks for another backing, through a chain, under a handler of the program's
    # own that prints the failed check's code.
    add_executable(bound bound.cpp "${PFIR_KERNEL}")
    target_include_directories(bound PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
    target_link_libraries(bound PRIVATE pfir_catenae)
    target_compile_options(bound PRIVATE -ffp-contract=off)

    # A backing of scalars read as bins through a cast: what the compiler says, and the bits.
    add_executable(cast cast.cpp)
    target_link_libraries(cast PRIVATE pfir_catenae)
    target_compile_options(cast PRIVATE -ffp-contract=off -Wall -Wextra -Wstrict-aliasing=1)
endif()

# The counted workloads, one image each (pfir_main.cpp says what each is), built as
# bench/CMakeLists.txt builds a workload: the image at the compiler's default fp contraction, and
# the stage's kernel, which a library would hold in its compiled core, with contraction off as that
# core is built. Each is catenae_icount_callmax_<name>, the ratchet's prefix for a workload counted
# a call at a time.
add_library(pfir_kernel OBJECT "${PFIR_KERNEL}")
target_include_directories(pfir_kernel PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(pfir_kernel PRIVATE pfir_library)
target_compile_options(pfir_kernel PRIVATE -ffp-contract=off)
# The kernel with GCC left to vectorize it, for the workloads named _vector.
add_library(pfir_kernel_vector OBJECT "${PFIR_KERNEL}")
target_include_directories(pfir_kernel_vector PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(pfir_kernel_vector PRIVATE pfir_library)
target_compile_options(pfir_kernel_vector PRIVATE -ffp-contract=off)
target_compile_definitions(pfir_kernel_vector PRIVATE SKETCH_PARTITIONED_FIR_VECTORIZED=1)
# And with its accumulating term made in two loops, for the workloads named _twopass.
add_library(pfir_kernel_twopass OBJECT "${PFIR_KERNEL}")
target_include_directories(pfir_kernel_twopass PRIVATE "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(pfir_kernel_twopass PRIVATE pfir_library)
target_compile_options(pfir_kernel_twopass PRIVATE -ffp-contract=off)
target_compile_definitions(pfir_kernel_twopass PRIVATE SKETCH_PARTITIONED_FIR_VECTORIZED=2)

# On a board, the bytes the tree's linker script gives data, less the 64 KB it keeps for the stack
# (platform/*.ld); a workload whose tables, rings and taps pass them, with 64 KB for the rest, has
# its tables and rings placed by the sketch's linker fragment in memory that script leaves unused
# (PFIR_BIG; pfir_big_<board>.ld). 0: a host, with no limit.
set(_pfir_data_bytes 0)
set(_pfir_fragment "")
if(CMAKE_SYSTEM_NAME STREQUAL "Generic")
    if(CMAKE_TOOLCHAIN_FILE MATCHES "m55")
        set(_pfir_data_bytes 2097152)
        set(_pfir_fragment "${CMAKE_CURRENT_LIST_DIR}/pfir_big_an547.ld")
    elseif(CMAKE_TOOLCHAIN_FILE MATCHES "m33")
        set(_pfir_data_bytes 4128768)
        set(_pfir_fragment "${CMAKE_CURRENT_LIST_DIR}/pfir_big_an505.ld")
    else()
        set(_pfir_data_bytes 4128768)
        set(_pfir_fragment "${CMAKE_CURRENT_LIST_DIR}/pfir_big_an386.ld")
    endif()
endif()
set(_pfir_kinds bare four fft_fir diagonal steady chain_four xfade design)

# pfir_workload(name kind hop taps channels [CALL frames] [SPREAD frames] [ORDER 0|1] [RING 0|1]
#               [VECTOR | TWOPASS])
function(pfir_workload name kind hop taps channels)
    cmake_parse_arguments(PARSE_ARGV 5 arg "VECTOR;TWOPASS" "CALL;SPREAD;ORDER;RING" "")
    set(_kernel pfir_kernel)
    if(arg_VECTOR)
        set(_kernel pfir_kernel_vector)
    elseif(arg_TWOPASS)
        set(_kernel pfir_kernel_twopass)
    endif()
    foreach(_option CALL SPREAD ORDER RING)
        if(NOT DEFINED arg_${_option})
            set(arg_${_option} 0)
        endif()
    endforeach()
    if(arg_CALL EQUAL 0)
        set(arg_CALL 64)
    endif()
    list(FIND _pfir_kinds ${kind} _index)
    # The bytes of the tables and the rings: 8 a bin in float, Hop + 1 bins a spectrum.
    math(EXPR _partitions "(${taps} + ${hop} - 1) / ${hop}")
    math(EXPR _spectrum "${_partitions} * (${hop} + 1) * 8")
    if(kind STREQUAL "four" OR kind STREQUAL "chain_four")
        math(EXPR _bytes "8 * ${_spectrum}")
    elseif(kind STREQUAL "xfade")
        math(EXPR _bytes "(2 * ${channels} * ${channels} + ${channels}) * ${_spectrum}")
    elseif(kind STREQUAL "design")
        set(_bytes ${_spectrum})
    elseif(kind STREQUAL "fft_fir")
        set(_bytes 0)
    else()
        math(EXPR _bytes "(${channels} * ${channels} + ${channels}) * ${_spectrum}")
    endif()
    math(EXPR _needs "${_bytes} + (${taps} + 2991) * 4 + 65536")
    set(_big 0)
    if(_pfir_data_bytes GREATER 0 AND _needs GREATER _pfir_data_bytes)
        set(_big 1)
    endif()
    set(_target catenae_icount_callmax_${name})
    add_executable(${_target} pfir_main.cpp $<TARGET_OBJECTS:${_kernel}>)
    target_compile_definitions(${_target} PRIVATE PFIR_KIND=${_index} PFIR_HOP=${hop} PFIR_TAPS=${taps}
                                                  PFIR_CH=${channels} PFIR_CALL=${arg_CALL} PFIR_SPREAD=${arg_SPREAD}
                                                  PFIR_ORDER=${arg_ORDER} PFIR_RING=${arg_RING} PFIR_BIG=${_big})
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${PFIR_CATENAE_ROOT}/tools/probe")
    target_link_libraries(${_target} PRIVATE pfir_library ${PFIR_HANDLER})
    if(_big)
        # Through -Wl the fragment reaches ld ahead of the tree's script, which the driver passes
        # last: ld inserts what a script holds before its INSERT, and finds .bss only in a later one.
        target_link_options(${_target} PRIVATE "-Wl,-T,${_pfir_fragment}")
    endif()
endfunction()

# One path, true stereo and true stereo composed of four mono stages, at hops of 128 and 512, their
# responses 0.05, 0.25, 0.5 and 2 s at 48 kHz, in callbacks of 64 frames: the work on the completing
# call, and spread over the hop less a callback.
foreach(_hop IN ITEMS 128 512)
    math(EXPR _spread "${_hop} - 64")
    foreach(_length IN ITEMS 0s05:2400 0s25:12000 0s5:24000 2s:96000)
        string(REPLACE ":" ";" _parts "${_length}")
        list(GET _parts 0 _lname)
        list(GET _parts 1 _taps)
        pfir_workload(mono_${_hop}_${_lname} bare ${_hop} ${_taps} 1)
        pfir_workload(mono_${_hop}_${_lname}_spread bare ${_hop} ${_taps} 1 SPREAD ${_spread})
        pfir_workload(stereo_${_hop}_${_lname} bare ${_hop} ${_taps} 2)
        pfir_workload(stereo_${_hop}_${_lname}_spread bare ${_hop} ${_taps} 2 SPREAD ${_spread})
        pfir_workload(four_${_hop}_${_lname} four ${_hop} ${_taps} 2)
        pfir_workload(four_${_hop}_${_lname}_spread four ${_hop} ${_taps} 2 SPREAD ${_spread})
    endforeach()
endforeach()

# True stereo, 0.5 s, in other callbacks: spread over the hop less the callback.
foreach(_shape IN ITEMS 128:16 128:32 512:16 512:32 512:128 512:256)
    string(REPLACE ":" ";" _parts "${_shape}")
    list(GET _parts 0 _hop)
    list(GET _parts 1 _call)
    math(EXPR _spread "${_hop} - ${_call}")
    pfir_workload(stereo_${_hop}_0s5_c${_call} bare ${_hop} 24000 2 CALL ${_call})
    pfir_workload(stereo_${_hop}_0s5_c${_call}_spread bare ${_hop} 24000 2 CALL ${_call} SPREAD ${_spread})
endforeach()

# True stereo, 0.5 s, in the working design's order of the sum, over a ring of scalars, and with
# the kernel left to the compiler's vectorizer, as it is written and in two loops.
foreach(_hop IN ITEMS 128 512)
    pfir_workload(stereo_${_hop}_0s5_byinput bare ${_hop} 24000 2 ORDER 1)
    pfir_workload(stereo_${_hop}_0s5_scalars bare ${_hop} 24000 2 RING 1)
    pfir_workload(stereo_${_hop}_0s5_vector bare ${_hop} 24000 2 VECTOR)
    pfir_workload(stereo_${_hop}_0s5_twopass bare ${_hop} 24000 2 TWOPASS)
endforeach()

# The library's fft_fir and the sketch at one partition: 255 taps in hops of 256, mono and stereo.
pfir_workload(fft_fir_mono fft_fir 256 255 1)
pfir_workload(fft_fir_stereo fft_fir 256 255 2)
pfir_workload(one_mono diagonal 256 255 1)
pfir_workload(one_stereo diagonal 256 255 2)

# Inside steady<>, and true stereo composed in a chain; and the faded exchange: 0.5 s.
foreach(_hop IN ITEMS 128 512)
    math(EXPR _spread "${_hop} - 64")
    pfir_workload(steady_mono_${_hop}_0s5 steady ${_hop} 24000 1)
    pfir_workload(steady_mono_${_hop}_0s5_spread steady ${_hop} 24000 1 SPREAD ${_spread})
    pfir_workload(steady_stereo_${_hop}_0s5 steady ${_hop} 24000 2)
    pfir_workload(steady_stereo_${_hop}_0s5_spread steady ${_hop} 24000 2 SPREAD ${_spread})
    pfir_workload(chain_four_${_hop}_0s5 chain_four ${_hop} 24000 2)
    pfir_workload(chain_four_${_hop}_0s5_spread chain_four ${_hop} 24000 2 SPREAD ${_spread})
    pfir_workload(xfade_mono_${_hop}_0s5 xfade ${_hop} 24000 1)
    pfir_workload(xfade_stereo_${_hop}_0s5 xfade ${_hop} 24000 2)
    pfir_workload(design_${_hop}_2s design ${_hop} 96000 1)
endforeach()

# The faded hop's old sum, checked on a host: bit for bit a second stage's that ran that design.
if(NOT CMAKE_CROSSCOMPILING)
    add_executable(pfir_verify_xfade pfir_main.cpp $<TARGET_OBJECTS:pfir_kernel>)
    target_compile_definitions(pfir_verify_xfade PRIVATE PFIR_KIND=6 PFIR_HOP=128 PFIR_TAPS=2400 PFIR_CH=2 PFIR_VERIFY=1)
    target_include_directories(pfir_verify_xfade PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${PFIR_CATENAE_ROOT}/tools/probe")
    target_link_libraries(pfir_verify_xfade PRIVATE pfir_library ${PFIR_HANDLER})
endif()
