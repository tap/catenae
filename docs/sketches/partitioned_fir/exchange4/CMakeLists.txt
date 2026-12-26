# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/partitioned_fir/exchange4): the exchange of issue 131 and its evidence,
# over a copy of the checkout's include/ in the build tree with mailbox.patch applied. README.md has
# the commands. EXCHANGE4_BUILD is a build tree of the library, for its generated catenae/config.h
# (its generated/include, or its catenae/generated/include) and, on the host, for libcatenae.a.
# Not part of catenae's build.
cmake_minimum_required(VERSION 3.20)
project(exchange4_sketch LANGUAGES C CXX)

get_filename_component(_root "${CMAKE_CURRENT_LIST_DIR}/../../../.." ABSOLUTE)
set(EXCHANGE4_BUILD "${_root}/build" CACHE PATH "a build tree of the library")
set(_generated "")
foreach(_candidate IN ITEMS "${EXCHANGE4_BUILD}/generated/include"
                            "${EXCHANGE4_BUILD}/catenae/generated/include")
    if(NOT _generated AND EXISTS "${_candidate}/catenae/config.h")
        set(_generated "${_candidate}")
    endif()
endforeach()
if(NOT _generated)
    message(FATAL_ERROR "EXCHANGE4_BUILD holds no generated catenae/config.h")
endif()

set(_patched "${CMAKE_CURRENT_BINARY_DIR}/patched")
file(REMOVE_RECURSE "${_patched}")
file(COPY "${_root}/include" DESTINATION "${_patched}")
execute_process(COMMAND patch -s -p1 -i "${CMAKE_CURRENT_LIST_DIR}/mailbox.patch"
                WORKING_DIRECTORY "${_patched}" RESULT_VARIABLE _failed)
if(_failed)
    message(FATAL_ERROR "mailbox.patch did not apply to this checkout's include/")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-fno-exceptions -fno-rtti -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

add_library(exchange4 INTERFACE)
target_include_directories(exchange4 INTERFACE "${_patched}/include" "${_generated}"
                                               "${CMAKE_CURRENT_LIST_DIR}")
add_library(exchange4_trap OBJECT "${_root}/src/handler/trap.cpp")
target_link_libraries(exchange4_trap PRIVATE exchange4)

add_executable(facts4 facts4.cpp) # its own check handler
target_link_libraries(facts4 PRIVATE exchange4)

# The counted calls, one image each: count4.py runs them, on the host and on a Cortex-M.
foreach(_serial IN ITEMS 0 1)
    foreach(_bytes IN ITEMS 16 32 64)
        foreach(_op IN ITEMS 0 1 2 3 4 5 7 8 9 10 11 12 13)
            set(_name count4_${_serial}_${_bytes}_${_op})
            add_executable(${_name} count4.cpp)
            target_link_libraries(${_name} PRIVATE exchange4 exchange4_trap)
            target_include_directories(${_name} PRIVATE "${_root}/tools/probe")
            target_compile_definitions(${_name} PRIVATE COUNT4_OP=${_op} COUNT4_BYTES=${_bytes}
                                                        COUNT4_SERIAL=${_serial})
        endforeach()
    endforeach()
endforeach()
if(CMAKE_CROSSCOMPILING)
    return()
endif()

find_package(Threads REQUIRED)

foreach(_name IN ITEMS model4 schedule4 threads4)
    add_executable(${_name} ${_name}.cpp)
    target_link_libraries(${_name} PRIVATE exchange4 exchange4_trap Threads::Threads)
endforeach()

# The stage the library has, served by an exchange (served4.cpp), over the build tree's core; and
# under the thread sanitizer over the core's sources, so that its reads of a table are seen.
add_executable(served4 served4.cpp)
target_link_libraries(served4 PRIVATE exchange4 exchange4_trap Threads::Threads
                                      "${EXCHANGE4_BUILD}/libcatenae.a")
add_executable(served4_tsan served4.cpp "${_root}/src/fft.cpp" "${_root}/src/fft_mixed.cpp"
                            "${_root}/src/fft_fir.cpp" "${_root}/src/handler/trap.cpp")
target_link_libraries(served4_tsan PRIVATE exchange4 Threads::Threads)
target_compile_options(served4_tsan PRIVATE -g -fsanitize=thread)
target_link_options(served4_tsan PRIVATE -fsanitize=thread)

# The threads and the facts again, under the sanitizers.
add_executable(threads4_tsan threads4.cpp "${_root}/src/handler/trap.cpp")
target_link_libraries(threads4_tsan PRIVATE exchange4 Threads::Threads)
target_compile_options(threads4_tsan PRIVATE -g -fsanitize=thread)
target_link_options(threads4_tsan PRIVATE -fsanitize=thread)
foreach(_name IN ITEMS facts4 schedule4)
    add_executable(${_name}_san ${_name}.cpp)
    target_link_libraries(${_name}_san PRIVATE exchange4)
    target_compile_options(${_name}_san PRIVATE -g -fsanitize=address,undefined
                                                -fno-sanitize-recover=all)
    target_link_options(${_name}_san PRIVATE -fsanitize=address,undefined)
endforeach()
target_sources(schedule4_san PRIVATE "${_root}/src/handler/trap.cpp")
