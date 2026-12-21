# Copyright 2026 Timothy Place
#
# Getting started's programs: a project of its own that adds a catenae checkout, as a reader's
# would. From the checkout's root:
#
#   cmake -S tutorial -B build-tutorial -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-tutorial
#   cd build-tutorial && ./first_sound
#
# Each step is one program that writes a WAV file, but step 3, which plays through the sound card
# by RtAudio, fetched at a pinned release (on Linux, with ALSA's headers installed:
# libasound2-dev). -DTUTORIAL_LIVE=OFF leaves it out.
cmake_minimum_required(VERSION 3.25)
project(getting_started LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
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
foreach(step IN ITEMS first_sound bassline same_sound echo bassline_vca)
    add_executable(${step} ${step}.cpp)
    target_link_libraries(${step} PRIVATE catenae::catenae catenae::trap_handler)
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
    add_executable(live live.cpp)
    target_link_libraries(live PRIVATE catenae::catenae catenae::trap_handler rtaudio)
endif()
# ANCHOR_END: live

# What catenae's battery asks: each program builds clean under its warnings, and each step that
# writes a file runs, the check after step 2. A Cortex-M board's 4 MB holds no step's sound: the
# steps are built there and run where they have the memory.
if(TUTORIAL_CHECKED)
    enable_testing()
    foreach(step IN ITEMS first_sound bassline same_sound echo bassline_vca)
        target_link_libraries(${step} PRIVATE catenae::test_warnings)
    endforeach()
    if(NOT CATENAE_BARE_METAL)
        foreach(step IN ITEMS first_sound bassline echo bassline_vca)
            add_test(NAME tutorial.${step} COMMAND ${step})
        endforeach()
        add_test(NAME tutorial.same_sound COMMAND same_sound)
        set_tests_properties(tutorial.bassline PROPERTIES FIXTURES_SETUP bassline_wav)
        set_tests_properties(tutorial.same_sound PROPERTIES FIXTURES_REQUIRED bassline_wav
                                                            PASS_REGULAR_EXPRESSION "the same bits")
    endif()
endif()
