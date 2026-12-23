# Copyright 2026 Timothy Place
#
# Getting started's programs: a project of its own that adds a catenae checkout, as a reader's
# would. From the checkout's root:
#
#   cmake -S tutorial -B build-tutorial -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-tutorial --config Release
#   cd build-tutorial && ./first_sound
#
# Each step is one program that writes a WAV file, but step 3, which plays through the sound card
# by RtAudio, fetched at a pinned release (on Linux, with ALSA's headers installed:
# libasound2-dev). -DTUTORIAL_LIVE=OFF leaves it out.
cmake_minimum_required(VERSION 3.25)
project(getting_started LANGUAGES CXX)

# C++17 is all catenae asks. Its battery builds these at 20 and 23 too.
set(CATENAE_CXX_STANDARD 17 CACHE STRING "C++ standard: 17, 20 or 23")
set(CMAKE_CXX_STANDARD ${CATENAE_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# catenae's own battery builds these programs under its warnings, as errors, and tests them
# (tests/CMakeLists.txt).
option(TUTORIAL_CHECKED "Build under catenae's warnings, as errors, and test the steps" OFF)
if(TUTORIAL_CHECKED)
    set(CATENAE_WERROR ON)
endif()

# ANCHOR: catenae
set(CATENAE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." CACHE PATH "the catenae checkout to build against")
add_subdirectory("${CATENAE_ROOT}" catenae)
# ANCHOR_END: catenae

# ANCHOR: steps
# check_failed.cpp is the handler: what catenae calls when a call breaks one of its rules.
# catenae::contraction keeps the compiler from fusing a multiply and an add into one operation,
# which rounds once where two round twice: without it two programs need not compute the same bits.
foreach(step IN ITEMS first_sound bassline same_sound echo bassline_vca)
    add_executable(${step} ${step}.cpp check_failed.cpp)
    target_link_libraries(${step} PRIVATE catenae::catenae catenae::contraction)
endforeach()
# ANCHOR_END: steps

# ANCHOR: live
option(TUTORIAL_LIVE "Build step 3's program, which plays through the sound card" ON)
if(TUTORIAL_LIVE)
    include(FetchContent)
    set(RTAUDIO_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(RTAUDIO_BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(rtaudio GIT_REPOSITORY https://github.com/thestk/rtaudio.git
                                 GIT_TAG b4f04903312e0e0efffbe77655172e0f060dc085) # 6.0.1
    FetchContent_MakeAvailable(rtaudio)
    add_executable(live live.cpp check_failed.cpp)
    target_link_libraries(live PRIVATE catenae::catenae catenae::contraction rtaudio)
endif()
# ANCHOR_END: live

# What catenae's battery asks: each program builds clean under its warnings, and each step that
# writes a file runs, the check after step 2. A Cortex-M board runs step 1 alone: its sound is
# 1.5 MB, and steps 2, 4 and 5 each ask for 6 MB or more, their sound and their controls, where
# a board has 4 MB of data or 2. They are built there all the same. And the handler is seen at
# work: short_output.cpp, which no page shows, passes an output too small, and must stop at
# check 2 with the handler's line printed.
if(TUTORIAL_CHECKED)
    enable_testing()
    add_executable(short_output short_output.cpp check_failed.cpp)
    target_link_libraries(short_output PRIVATE catenae::catenae catenae::contraction)
    foreach(step IN ITEMS first_sound bassline same_sound echo bassline_vca short_output)
        target_link_libraries(${step} PRIVATE catenae::test_warnings)
    endforeach()
    add_test(NAME tutorial.first_sound COMMAND first_sound)
    add_test(NAME tutorial.a_failed_check_says_which
             COMMAND ${CMAKE_COMMAND} -DPROGRAM=$<TARGET_FILE:short_output> -DCODE=2
                     "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" -P "${CMAKE_CURRENT_SOURCE_DIR}/expect_check.cmake")
    if(NOT CATENAE_BARE_METAL)
        foreach(step IN ITEMS bassline echo bassline_vca)
            add_test(NAME tutorial.${step} COMMAND ${step})
        endforeach()
        add_test(NAME tutorial.same_sound COMMAND same_sound)
        set_tests_properties(tutorial.bassline PROPERTIES FIXTURES_SETUP bassline_wav)
        set_tests_properties(tutorial.same_sound PROPERTIES FIXTURES_REQUIRED bassline_wav
                                                            PASS_REGULAR_EXPRESSION "the same bits")
    endif()
endif()
