# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/structures): the structures' checks on a host and the
# workloads they are counted by, built over a build tree of the library (README.md says how). Not
# part of catenae's build.
#
# STRUCTURES_CATENAE_BUILD names a build tree of the checkout that holds libcatenae.a, its generated
# header and, for the checks, GoogleTest's sources: that library is linked, and nothing of catenae's
# is built again but the handler and GoogleTest. The check level is that library's.
cmake_minimum_required(VERSION 3.20)
project(partitioned_fir_structures LANGUAGES C CXX)

get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(_first "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(STRUCTURES_CATENAE_BUILD "${_root}/build" CACHE PATH
    "a build tree of the checkout that holds libcatenae.a")
if(NOT EXISTS "${STRUCTURES_CATENAE_BUILD}/libcatenae.a")
    message(FATAL_ERROR
        "STRUCTURES_CATENAE_BUILD holds no libcatenae.a (got '${STRUCTURES_CATENAE_BUILD}')")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")

# The library's test warnings as errors, over the sketches' headers too (catenae_test_warnings).
set(CATENAE_WERROR ON)
include("${_root}/cmake/catenae_warnings.cmake")

add_library(st_core STATIC IMPORTED)
set_target_properties(st_core PROPERTIES
    IMPORTED_LOCATION "${STRUCTURES_CATENAE_BUILD}/libcatenae.a")
target_include_directories(st_core INTERFACE
    "${_root}/include" "${STRUCTURES_CATENAE_BUILD}/generated/include")
add_library(st_handler STATIC "${_root}/src/handler/trap.cpp")
target_link_libraries(st_handler PRIVATE st_core)

set(_includes "${CMAKE_CURRENT_LIST_DIR}" "${_first}/third" "${_first}/second")
set(_kernels "${CMAKE_CURRENT_LIST_DIR}/structures_kernel.cpp"
    "${_first}/second/partitioned_fir_kernel2.cpp")

if(NOT CMAKE_CROSSCOMPILING)
    set(_gtest "${STRUCTURES_CATENAE_BUILD}/_deps/googletest-src/googletest")
    find_package(Threads REQUIRED)
    add_library(st_gtest STATIC EXCLUDE_FROM_ALL "${_gtest}/src/gtest-all.cc")
    target_include_directories(st_gtest SYSTEM PUBLIC "${_gtest}/include" PRIVATE "${_gtest}")
    target_link_libraries(st_gtest PUBLIC Threads::Threads)

    option(STRUCTURES_SANITIZED "build structures_check_san" ON)
    set(_programs structures_check)
    if(STRUCTURES_SANITIZED)
        list(APPEND _programs structures_check_san)
    endif()
    foreach(_program IN LISTS _programs)
        add_executable(${_program} structures_check.cpp ${_kernels})
        target_include_directories(${_program} PRIVATE ${_includes} "${_root}/tests/support")
        target_link_libraries(${_program} PRIVATE st_core st_gtest st_handler catenae_test_warnings)
        target_compile_options(${_program} PRIVATE -ffp-contract=off)
    endforeach()
    if(STRUCTURES_SANITIZED)
        target_compile_options(structures_check_san PRIVATE
            -O1 -g1 -fsanitize=address,undefined -fno-sanitize-recover=all)
        target_link_options(structures_check_san PRIVATE -fsanitize=address,undefined)
    endif()
endif()

# The counted workloads: each image at the compiler's default contraction, the kernels at none, as
# ../CMakeLists.txt builds its own. On a board every table and ring goes where the first sketch's
# linker fragment puts them.
add_library(st_kernels OBJECT ${_kernels})
target_include_directories(st_kernels PRIVATE ${_includes})
target_link_libraries(st_kernels PRIVATE st_core catenae_test_warnings)
target_compile_options(st_kernels PRIVATE -ffp-contract=off)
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

# st_workload(NAME KIND M HOP TAPS PATHS SET FADE [COUNTED]): COUNTED frames, 4,096 without it.
function(st_workload name kind m hop taps paths set fade)
    set(_target catenae_icount_callmax_${name})
    add_executable(${_target} structures_main.cpp $<TARGET_OBJECTS:st_kernels>)
    set(_big 0)
    if(_fragment)
        set(_big 1)
        target_link_options(${_target} PRIVATE "-Wl,-T,${_fragment}")
    endif()
    target_compile_definitions(${_target} PRIVATE
        ST_KIND=${kind} ST_M=${m} ST_HOP=${hop} ST_TAPS=${taps} ST_CALL=64 ST_PATHS=${paths}
        ST_SET=${set} ST_FADE=${fade} ST_BIG=${_big})
    if(ARGC GREATER 8)
        target_compile_definitions(${_target} PRIVATE ST_COUNTED=${ARGV8})
    endif()
    target_include_directories(${_target} PRIVATE ${_includes} "${_root}/tools/probe")
    target_link_libraries(${_target} PRIVATE st_core st_handler catenae_test_warnings)
endfunction()

# <structure>_<hop>_<length>_<paths>p[_step | _fade]: at rest, and with a design set before every
# hop. The rows of 2 s are at rest alone.
foreach(_structure IN ITEMS
        p0:0:1 kept:1:1 padded:2:1 joined:3:1 strided3:4:3 along4:5:4 along8:5:8 along16:5:16)
    string(REPLACE ":" ";" _parts "${_structure}")
    list(GET _parts 0 _name)
    list(GET _parts 1 _kind)
    list(GET _parts 2 _m)
    foreach(_hop IN ITEMS 128 512)
        foreach(_paths IN ITEMS 2 4)
            set(_base ${_name}_${_hop}_0s5_${_paths}p)
            st_workload(${_base} ${_kind} ${_m} ${_hop} 24000 ${_paths} 0 0)
            st_workload(${_base}_step ${_kind} ${_m} ${_hop} 24000 ${_paths} 1 0)
            st_workload(${_base}_fade ${_kind} ${_m} ${_hop} 24000 ${_paths} 1 1)
        endforeach()
        st_workload(${_name}_${_hop}_2s_4p ${_kind} ${_m} ${_hop} 96000 4 0 0)
    endforeach()
endforeach()

# On the boards alone, at rest: responses of 0.04, 0.1 and 0.2 s, C at two more lengths of its
# partition, and S1 at M 16 and Hop 512 over 32 hops, where 4,096 frames are 8 and so half of its
# groups' turns.
if(CMAKE_SYSTEM_NAME STREQUAL "Generic")
    foreach(_hop IN ITEMS 128 512)
        foreach(_paths IN ITEMS 2 4)
            foreach(_length IN ITEMS 0s04:1920 0s1:4800 0s2:9600)
                string(REPLACE ":" ";" _parts "${_length}")
                list(GET _parts 0 _name)
                list(GET _parts 1 _taps)
                set(_end ${_hop}_${_name}_${_paths}p)
                st_workload(p0_${_end} 0 1 ${_hop} ${_taps} ${_paths} 0 0)
                st_workload(strided2_${_end} 4 2 ${_hop} ${_taps} ${_paths} 0 0)
                st_workload(strided3_${_end} 4 3 ${_hop} ${_taps} ${_paths} 0 0)
                st_workload(along8_${_end} 5 8 ${_hop} ${_taps} ${_paths} 0 0)
            endforeach()
            foreach(_m IN ITEMS 2 7)
                st_workload(strided${_m}_${_hop}_0s5_${_paths}p 4 ${_m} ${_hop} 24000 ${_paths} 0 0)
            endforeach()
        endforeach()
    endforeach()
    foreach(_paths IN ITEMS 2 4)
        st_workload(along16_512_0s5_${_paths}p_long 5 16 512 24000 ${_paths} 0 0 16384)
    endforeach()
endif()
