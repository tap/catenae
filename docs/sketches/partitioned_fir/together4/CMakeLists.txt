# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/together4): the fourth sketch's stage (../fourth) served
# by the exchange (../exchange4), over a copy of the checkout's include/ in the build tree with
# ../exchange4/mailbox.patch applied. README.md has the commands. TOGETHER4_BUILD is a build tree of
# the library: its libcatenae.a and its generated catenae/config.h (generated/include). The check
# level is that library's. Not part of catenae's build.
cmake_minimum_required(VERSION 3.20)
project(together4_sketch LANGUAGES C CXX)

get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
get_filename_component(_first "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(TOGETHER4_BUILD "${_root}/build" CACHE PATH "a build tree of the library")
if(NOT EXISTS "${TOGETHER4_BUILD}/libcatenae.a")
    message(FATAL_ERROR "TOGETHER4_BUILD holds no libcatenae.a (got '${TOGETHER4_BUILD}')")
endif()

set(_patched "${CMAKE_CURRENT_BINARY_DIR}/patched")
file(REMOVE_RECURSE "${_patched}")
file(COPY "${_root}/include" DESTINATION "${_patched}")
execute_process(COMMAND patch -s -p1 -i "${_first}/exchange4/mailbox.patch"
                WORKING_DIRECTORY "${_patched}" RESULT_VARIABLE _failed)
if(_failed)
    message(FATAL_ERROR "mailbox.patch did not apply to this checkout's include/")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Wconversion -Wshadow
                    -ffp-contract=off)

add_library(t4 INTERFACE)
target_include_directories(t4 INTERFACE "${_patched}/include" "${TOGETHER4_BUILD}/generated/include"
                                        "${_first}/exchange4" "${_first}/fourth"
                                        "${CMAKE_CURRENT_LIST_DIR}")
target_link_libraries(t4 INTERFACE "${TOGETHER4_BUILD}/libcatenae.a")

# The calls counted, one image each: take4.py runs them, on the host and on a Cortex-M4F.
foreach(_op IN ITEMS 0 1 2 3 4)
    foreach(_first_frame IN ITEMS 0 1)
        foreach(_fade IN ITEMS 0 1)
            foreach(_ch IN ITEMS 1 2)
                set(_name take4_${_op}_${_first_frame}_${_fade}_${_ch})
                add_executable(${_name} take4.cpp "${_first}/fourth/partitioned_fir_kernel4.cpp"
                                        "${_root}/src/handler/trap.cpp")
                target_link_libraries(${_name} PRIVATE t4)
                target_include_directories(${_name} PRIVATE "${_root}/tools/probe")
                target_compile_definitions(${_name} PRIVATE TAKE4_OP=${_op} TAKE4_CH=${_ch}
                    TAKE4_FIRST=${_first_frame} TAKE4_FADE=${_fade})
            endforeach()
        endforeach()
    endforeach()
endforeach()
if(CMAKE_CROSSCOMPILING)
    return()
endif()

find_package(Threads REQUIRED)

# Each program plain, and under a sanitizer over the core's sources that touch a table, so that the
# designer's writes and the kernel's reads of one are seen.
foreach(_name IN ITEMS two_threads4 turns4 mistakes4 page4)
    set(_sources ${_name}.cpp "${_first}/fourth/partitioned_fir_kernel4.cpp"
        "${_root}/src/handler/trap.cpp")
    add_executable(${_name} ${_sources})
    target_link_libraries(${_name} PRIVATE t4 Threads::Threads)
    foreach(_kind IN ITEMS tsan:thread san:address,undefined)
        string(REPLACE ":" ";" _parts "${_kind}")
        list(GET _parts 0 _suffix)
        list(GET _parts 1 _sanitizer)
        add_executable(${_name}_${_suffix} EXCLUDE_FROM_ALL ${_sources} "${_root}/src/fft.cpp"
                                           "${_root}/src/fft_mixed.cpp")
        target_link_libraries(${_name}_${_suffix} PRIVATE t4 Threads::Threads)
        target_compile_options(${_name}_${_suffix} PRIVATE -g -fsanitize=${_sanitizer}
                                                           -fno-sanitize-recover=all)
        target_link_options(${_name}_${_suffix} PRIVATE -fsanitize=${_sanitizer})
    endforeach()
endforeach()
