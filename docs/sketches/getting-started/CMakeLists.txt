# The getting-started spike: a project of its own that adds this checkout of catenae, as a
# reader's would. Throwaway evidence (README.md); no part of the library's build reads it.
cmake_minimum_required(VERSION 3.20)
project(getting_started C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CATENAE_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/../../.. CACHE PATH "The catenae checkout to build against")
add_subdirectory(${CATENAE_SOURCE} catenae)

# The steps that write a file, the check that step 3 is step 2's bits, and a probe of a spec's defaults.
foreach(step first_sound bassline same_sound same_sound_file_scope bassline_vca)
    add_executable(${step} ${step}.cpp)
    target_link_libraries(${step} PRIVATE catenae::catenae catenae::trap_handler)
endforeach()
add_executable(defaults probe/defaults.cpp)
target_link_libraries(defaults PRIVATE catenae::catenae catenae::trap_handler)

# The sound card, by either library, each fetched at a pinned release when asked for.
include(FetchContent)

option(LIVE_MINIAUDIO "Build the live step with miniaudio" ON)
if(LIVE_MINIAUDIO)
    FetchContent_Declare(miniaudio GIT_REPOSITORY https://github.com/mackron/miniaudio.git GIT_TAG 0.11.22 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(miniaudio)
    add_executable(live_miniaudio live_miniaudio.cpp)
    target_link_libraries(live_miniaudio PRIVATE catenae::catenae catenae::trap_handler miniaudio)

    # Not a step: counts the callbacks miniaudio's null device makes in a second.
    add_executable(count_callbacks probe/count_callbacks.cpp)
    target_link_libraries(count_callbacks PRIVATE catenae::catenae catenae::trap_handler miniaudio)
endif()

option(LIVE_RTAUDIO "Build the live step with RtAudio" OFF)
if(LIVE_RTAUDIO)
    set(BUILD_SHARED_LIBS OFF)
    set(RTAUDIO_BUILD_TESTING OFF)
    FetchContent_Declare(rtaudio GIT_REPOSITORY https://github.com/thestk/rtaudio.git GIT_TAG 6.0.1 GIT_SHALLOW ON)
    FetchContent_MakeAvailable(rtaudio)
    add_executable(live_rtaudio live_rtaudio.cpp)
    target_link_libraries(live_rtaudio PRIVATE catenae::catenae catenae::trap_handler rtaudio)
endif()
