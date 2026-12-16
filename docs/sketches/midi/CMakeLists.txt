# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/midi): the MIDI queue's pieces docs/design/midi.md measures, built
# against the library as it is (MIDI_CATENAE_ROOT, a checkout; README.md says how). Not part of
# catenae's build.
cmake_minimum_required(VERSION 3.20)
project(midi_sketch LANGUAGES C CXX)

set(MIDI_CATENAE_ROOT "" CACHE PATH "a checkout of catenae")
if(NOT MIDI_CATENAE_ROOT)
    message(FATAL_ERROR "set MIDI_CATENAE_ROOT to a checkout of catenae")
endif()
set(CATENAE_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(CATENAE_BUILD_BENCH OFF CACHE BOOL "" FORCE)
add_subdirectory("${MIDI_CATENAE_ROOT}" catenae EXCLUDE_FROM_ALL)

set(_includes "${CMAKE_CURRENT_LIST_DIR}" "${MIDI_CATENAE_ROOT}/examples" "${MIDI_CATENAE_ROOT}/tools/probe")

if(NOT CMAKE_CROSSCOMPILING)
    find_package(Threads REQUIRED)
    foreach(_program host_check queue_threads clock_threads measure limit_check)
        add_executable(${_program} ${_program}.cpp)
        target_include_directories(${_program} PRIVATE ${_includes})
        target_link_libraries(${_program} PRIVATE catenae::catenae catenae::trap_handler Threads::Threads)
        target_compile_options(${_program} PRIVATE -ffp-contract=off -fno-exceptions -fno-rtti)
    endforeach()
    # Its own check handler, which exits with 100 + the code, each case in a child (trap_check.cpp).
    add_executable(trap_check trap_check.cpp)
    target_include_directories(trap_check PRIVATE ${_includes})
    target_link_libraries(trap_check PRIVATE catenae::catenae)
    target_compile_options(trap_check PRIVATE -ffp-contract=off -fno-exceptions -fno-rtti)
endif()

if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/midi_main.cpp")
# The counted workloads, one image a kind (midi_main.cpp lists them).
set(MIDI_SCENARIOS
    parse_note:1 parse_sysex:2 translate:3 parse_translate_push:4 stamp:5 voice:6 voice_play0:7 voice_play1:8
    voice_play4:9 voice_play16:10 voice_split1:11 voice_split4:12 voice_split16:13 drain_empty2:14
    voice_play1_noop:15 voice_play4_noop:16 voice_play16_noop:17 voice_split1_noop:18 voice_split4_noop:19
    voice_split16_noop:20 stamp_behind:21 parse_two_push:22)
foreach(_entry IN LISTS MIDI_SCENARIOS)
    string(REGEX MATCH "^([^:]+):([0-9]+)$" _ "${_entry}")
    set(_target catenae_icount_callmax_${CMAKE_MATCH_1})
    add_executable(${_target} midi_main.cpp)
    target_compile_definitions(${_target} PRIVATE MIDI_KIND=${CMAKE_MATCH_2})
    target_include_directories(${_target} PRIVATE ${_includes})
    target_link_libraries(${_target} PRIVATE catenae::catenae catenae::trap_handler)
    target_compile_options(${_target} PRIVATE -fno-exceptions -fno-rtti)
endforeach()

endif()

# The UART's receive interrupt as the producer, on the MPS2 and MPS3 boards (uart_main.cpp): the
# voice by play, and a queue of 4 drained without it (midi_uart_small).
if(CMAKE_CROSSCOMPILING AND EXISTS "${CMAKE_CURRENT_LIST_DIR}/uart_main.cpp")
    # The byte stream, as a header the program compares with and as the file QEMU feeds the UART.
    add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/midi_stream.h" "${CMAKE_CURRENT_BINARY_DIR}/midi_stream.bin"
                       COMMAND python3 "${CMAKE_CURRENT_LIST_DIR}/make_stream.py" "${CMAKE_CURRENT_BINARY_DIR}"
                       DEPENDS "${CMAKE_CURRENT_LIST_DIR}/make_stream.py")
    foreach(_uart midi_uart midi_uart_small)
        add_executable(${_uart} uart_main.cpp "${CMAKE_CURRENT_BINARY_DIR}/midi_stream.h")
        target_include_directories(${_uart} PRIVATE ${_includes} "${CMAKE_CURRENT_BINARY_DIR}")
        target_link_libraries(${_uart} PRIVATE catenae::catenae catenae::trap_handler)
        target_compile_options(${_uart} PRIVATE -fno-exceptions -fno-rtti)
        if(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "an505")
            target_compile_definitions(${_uart} PRIVATE MIDI_BOARD_AN505)
        elseif(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "an547")
            target_compile_definitions(${_uart} PRIVATE MIDI_BOARD_AN547)
        endif()
    endforeach()
    target_compile_definitions(midi_uart_small PRIVATE MIDI_UART_SMALL)
endif()
