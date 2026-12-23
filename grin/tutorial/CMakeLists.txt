# Copyright 2026 Timothy Place
# Build inside GRIN or against an installed CMake package.
cmake_minimum_required(VERSION 3.25)
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    project(grin_examples LANGUAGES CXX)
    find_package(grin CONFIG REQUIRED)
    enable_testing()
    set(GRIN_BUILD_TESTS ON)
endif()

set(programs message instrument conversation looking_glass schedule
             packet_cost units routing framing replay transaction time)
foreach(program IN LISTS programs)
    set(target grin_book_${program})
    add_executable(${target} ${program}.cpp)
    target_link_libraries(${target} PRIVATE grin::grin)
    set_target_properties(${target} PROPERTIES OUTPUT_NAME ${program})
    if(COMMAND grin_build_flags)
        grin_build_flags(${target} test)
    endif()
    if(GRIN_BUILD_TESTS)
        add_test(NAME ${target} COMMAND ${target})
    endif()
endforeach()

if(GRIN_BUILD_TESTS)
    find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../guide/check.py")
        add_test(NAME grin_book_transcripts
            COMMAND "${Python3_EXECUTABLE}" -B "${CMAKE_CURRENT_SOURCE_DIR}/../guide/check.py"
                    --bin-dir "$<TARGET_FILE_DIR:grin_book_message>")
    endif()
endif()
