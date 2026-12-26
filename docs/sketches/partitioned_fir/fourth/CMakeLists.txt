# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/fourth): the checks on a host and the counted workloads,
# built over a build tree of the library (README.md says how). Not part of catenae's build.
#
# FOURTH_CATENAE_BUILD names a build tree of the checkout that holds libcatenae.a, its generated
# header and, for the checks, GoogleTest's sources. The check level is that library's.
cmake_minimum_required(VERSION 3.20)
project(partitioned_fir_fourth LANGUAGES C CXX)

get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(_first "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(FOURTH_CATENAE_BUILD "${_root}/build" CACHE PATH
    "a build tree of the checkout that holds libcatenae.a")
if(NOT EXISTS "${FOURTH_CATENAE_BUILD}/libcatenae.a")
    message(FATAL_ERROR
        "FOURTH_CATENAE_BUILD holds no libcatenae.a (got '${FOURTH_CATENAE_BUILD}')")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")

# The library's test warnings as errors, over the sketches' headers too (catenae_test_warnings).
set(CATENAE_WERROR ON)
include("${_root}/cmake/catenae_warnings.cmake")

add_library(f4_core STATIC IMPORTED)
set_target_properties(f4_core PROPERTIES
    IMPORTED_LOCATION "${FOURTH_CATENAE_BUILD}/libcatenae.a")
target_include_directories(f4_core INTERFACE
    "${_root}/include" "${FOURTH_CATENAE_BUILD}/generated/include")
add_library(f4_handler STATIC "${_root}/src/handler/trap.cpp")
target_link_libraries(f4_handler PRIVATE f4_core)

# The stage's kernel at no contraction, as it would be in the compiled core.
add_library(f4_kernel OBJECT partitioned_fir_kernel4.cpp)
target_link_libraries(f4_kernel PRIVATE f4_core catenae_test_warnings)
target_compile_options(f4_kernel PRIVATE -ffp-contract=off)

if(NOT CMAKE_CROSSCOMPILING)
    set(_gtest "${FOURTH_CATENAE_BUILD}/_deps/googletest-src/googletest")
    find_package(Threads REQUIRED)
    add_library(f4_gtest STATIC EXCLUDE_FROM_ALL "${_gtest}/src/gtest-all.cc")
    target_include_directories(f4_gtest SYSTEM PUBLIC "${_gtest}/include" PRIVATE "${_gtest}")
    target_link_libraries(f4_gtest PUBLIC Threads::Threads)

    # The structures' sketch, whose C at M 3 these are compared with, and the first kernel's fade.
    set(_old "${_first}/structures/structures_kernel.cpp"
        "${_first}/second/partitioned_fir_kernel2.cpp")
    set(_old_includes "${_first}/structures" "${_first}/third" "${_first}/second")

    option(FOURTH_SANITIZED "build each check again under ASan and UBSan" ON)
    set(_programs takeup4 stage4 accuracy4)
    foreach(_program IN LISTS _programs)
        set(_names ${_program})
        if(FOURTH_SANITIZED)
            list(APPEND _names ${_program}_san)
        endif()
        foreach(_name IN LISTS _names)
            add_executable(${_name} ${_program}.cpp partitioned_fir_kernel4.cpp ${_old})
            target_include_directories(${_name} PRIVATE
                "${CMAKE_CURRENT_LIST_DIR}" ${_old_includes} "${_root}/tests/support")
            target_link_libraries(${_name} PRIVATE
                f4_core f4_gtest f4_handler catenae_test_warnings)
            target_compile_options(${_name} PRIVATE -ffp-contract=off)
        endforeach()
        if(FOURTH_SANITIZED)
            target_compile_options(${_program}_san PRIVATE
                -O1 -g1 -fsanitize=address,undefined -fno-sanitize-recover=all)
            target_link_options(${_program}_san PRIVATE -fsanitize=address,undefined)
        endif()
    endforeach()

    # A design for another ring, its own check_failed in the trap's place.
    add_executable(bound4 bound4.cpp partitioned_fir_kernel4.cpp)
    target_include_directories(bound4 PRIVATE "${CMAKE_CURRENT_LIST_DIR}" "${_root}/tests/support")
    target_link_libraries(bound4 PRIVATE f4_core catenae_test_warnings)
    target_compile_options(bound4 PRIVATE -ffp-contract=off
        $<$<CXX_COMPILER_ID:Clang>:-Wno-missing-noreturn>) # the library's declaration withholds it
endif()

# The counted workloads: each image at the compiler's default contraction, the kernel at none, as
# ../CMakeLists.txt builds its own. On a board every table and ring goes where the first sketch's
# linker fragment puts them.
set(_fragment "")
if(CMAKE_SYSTEM_NAME STREQUAL "Generic")
    if(CMAKE_TOOLCHAIN_FILE MATCHES "m55")
        set(_fragment "${_first}/pfir_big_an547.ld")
    elseif(CMAKE_TOOLCHAIN_FILE MATCHES "m33")
        set(_fragment "${_first}/pfir_big_an505.ld")
    else()
        set(_fragment "${_first}/pfir_big_an386.ld")
    endif()
endif()

# An image that designs and fades and prints nothing, for scripts/link_gate.py.
add_executable(f4_image image4.cpp $<TARGET_OBJECTS:f4_kernel>)
target_link_libraries(f4_image PRIVATE f4_core f4_handler catenae_test_warnings)

# f4_workload(NAME HOP TAPS PATHS [KEY=VALUE...]): PATHS 1, 2 or 4; a key is a macro of
# pfir4_main.cpp's without its F4_.
function(f4_workload name hop taps paths)
    set(KIND 0)
    set(CALL 64)
    set(ORDER input_oldest)
    set(FIRST 0)
    set(SET 0)
    set(FADE 0)
    foreach(_pair IN LISTS ARGN)
        string(REPLACE "=" ";" _parts "${_pair}")
        list(GET _parts 0 _key)
        list(GET _parts 1 ${_key})
    endforeach()
    set(_ch 2)
    if(paths EQUAL 1)
        set(_ch 1)
    endif()
    set(_big 0)
    set(_target catenae_icount_callmax_${name})
    add_executable(${_target} pfir4_main.cpp $<TARGET_OBJECTS:f4_kernel>)
    if(_fragment)
        set(_big 1)
        target_link_options(${_target} PRIVATE "-Wl,-T,${_fragment}")
    endif()
    target_compile_definitions(${_target} PRIVATE
        F4_KIND=${KIND} F4_CH=${_ch} F4_HOP=${hop} F4_TAPS=${taps} F4_CALL=${CALL}
        F4_PATHS=${paths} F4_ORDER=${ORDER} F4_FIRST=${FIRST} F4_SET=${SET} F4_FADE=${FADE}
        F4_BIG=${_big})
    target_include_directories(${_target} PRIVATE
        "${CMAKE_CURRENT_LIST_DIR}" "${_root}/tools/probe")
    target_link_libraries(${_target} PRIVATE f4_core f4_handler catenae_test_warnings)
endfunction()

foreach(_hop IN ITEMS 128 512)
    foreach(_paths IN ITEMS 1 2 4)
        # At rest, five lengths.
        foreach(_length IN ITEMS 0s04:1920 0s1:4800 0s2:9600 0s5:24000 2s:96000)
            string(REPLACE ":" ";" _parts "${_length}")
            list(GET _parts 0 _name)
            list(GET _parts 1 _taps)
            f4_workload(rest_${_hop}_${_name}_${_paths}p ${_hop} ${_taps} ${_paths})
        endforeach()
        # A step and a fade a hop, set before its first callback and before its last.
        math(EXPR _last "${_hop} / 64")
        foreach(_rule IN ITEMS next:0 first:1)
            string(REPLACE ":" ";" _parts "${_rule}")
            list(GET _parts 0 _name)
            list(GET _parts 1 _first)
            foreach(_place IN ITEMS early:1 late:${_last})
                string(REPLACE ":" ";" _parts "${_place}")
                list(GET _parts 0 _when)
                list(GET _parts 1 _set)
                set(_end ${_hop}_0s5_${_paths}p_${_name}_${_when})
                f4_workload(step_${_end} ${_hop} 24000 ${_paths} FIRST=${_first} SET=${_set})
                f4_workload(fade_${_end} ${_hop} 24000 ${_paths} FIRST=${_first} SET=${_set} FADE=1)
            endforeach()
        endforeach()
        # The other orders of the sum, and the designer.
        f4_workload(newest_${_hop}_0s5_${_paths}p ${_hop} 24000 ${_paths} ORDER=input_newest)
        f4_workload(draft_${_hop}_0s5_${_paths}p ${_hop} 24000 ${_paths} ORDER=draft)
        f4_workload(design_${_hop}_0s5_${_paths}p ${_hop} 24000 ${_paths} KIND=2)
    endforeach()
endforeach()

# One response a channel, beside the library's fft_fir at the longest response its hop takes, and at
# the shortest power of two that takes 0.04, 0.1, 0.2 and 0.5 s. fft_fir's hop of 32,768 is past
# what this stage has.
foreach(_row IN ITEMS 128:129 256:257 512:513 1024:1025 2048:1920 8192:4800 16384:9600)
    string(REPLACE ":" ";" _parts "${_row}")
    list(GET _parts 0 _hop)
    list(GET _parts 1 _taps)
    f4_workload(short_${_hop}_${_taps}_1p ${_hop} ${_taps} 1)
    f4_workload(library_${_hop}_${_taps}_1p ${_hop} ${_taps} 1 KIND=1)
endforeach()
if(NOT CMAKE_TOOLCHAIN_FILE MATCHES "m55") # its double transform's tables pass the board's ITCM
    f4_workload(library_32768_24000_1p 32768 24000 1 KIND=1)
endif()
# This stage at the shorter hops that hold the library's longest responses.
foreach(_row IN ITEMS 64:129 128:257 128:513 256:513 128:1025 256:1025 512:1025)
    string(REPLACE ":" ";" _parts "${_row}")
    list(GET _parts 0 _hop)
    list(GET _parts 1 _taps)
    f4_workload(short_${_hop}_${_taps}_1p ${_hop} ${_taps} 1)
endforeach()
