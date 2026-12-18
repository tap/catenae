# Copyright 2026 Timothy Place
#
# A library written on catenae as one outside it would be: a project of its own, `outside`, that
# adds a catenae checkout as a subdirectory and is tested with the test support catenae offers
# (cmake/catenae_testing.cmake). catenae's battery configures, builds and tests it
# (tests/CMakeLists.txt, consumer.BuildsAndPassesItsTests), so that the offer is tried as such a
# library meets it without catenae naming one. It holds one stage in a namespace of its own, opened
# with the check level's word, and a function that answers by a transform in a second, opened with
# the FFT back ends'; its battery on an image catenae_add_test_image() makes; one compile-fail case;
# and link cases that show its compiled functions, which take no type of catenae's, built at one
# level, or for one choice of back ends, do not link into an image built at the other or for
# another.
cmake_minimum_required(VERSION 3.25)
project(outside LANGUAGES CXX)

set(CATENAE_ROOT "" CACHE PATH "the catenae checkout this library is written on")
if(NOT EXISTS "${CATENAE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "CATENAE_ROOT names no catenae checkout (got '${CATENAE_ROOT}')")
endif()

# The standard and the flags, as catenae's own build has them: no exceptions and no RTTI anywhere,
# the test framework included.
set(CATENAE_CXX_STANDARD 17 CACHE STRING "C++ standard: 17, 20 or 23")
set(CMAKE_CXX_STANDARD ${CATENAE_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/EHs-c-;/GR->")
    add_compile_definitions(_HAS_EXCEPTIONS=0)
else()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-rtti>")
endif()

# catenae, with its test support and its warnings as errors, as this library holds itself to them.
set(CATENAE_TEST_SUPPORT ON)
set(CATENAE_WERROR ON)
add_subdirectory("${CATENAE_ROOT}" catenae)
enable_testing()

add_library(outside_headers INTERFACE)
target_include_directories(outside_headers INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/include")

add_library(outside STATIC src/spectrum.cpp src/trim.cpp)
target_link_libraries(outside PUBLIC catenae::catenae outside_headers PRIVATE catenae::library_warnings
                                                                              catenae::contraction)

# Its battery.
catenae_add_test_image(outside_tests SOURCES tests/test_trim.cpp)
target_link_libraries(outside_tests PRIVATE outside)

# The battery again, as an image built from another's sources is: its tests under a prefix, with a
# limit of their own, and off the list of images the site runs. On a hosted target CTest is asked
# for its tests (check_options.cmake): the prefixed ones carry the limit, the others 300 s.
catenae_add_test_image(outside_tests_again SOURCES tests/test_trim.cpp TEST_PREFIX again. TIMEOUT 120
                       EMULATED_TIMEOUT 600 NOT_ON_SITE)
target_link_libraries(outside_tests_again PRIVATE outside)
get_property(_images GLOBAL PROPERTY CATENAE_TEST_IMAGES)
if(CATENAE_BARE_METAL)
    # A bare-metal image runs once under QEMU, and the site lists none.
    if(NOT "${_images}" STREQUAL "")
        message(FATAL_ERROR "the site's list is '${_images}' on a bare-metal target, where it lists none")
    endif()
elseif(NOT "outside_tests" IN_LIST _images OR "outside_tests_again" IN_LIST _images)
    message(FATAL_ERROR "the site's list is '${_images}': outside_tests on it, outside_tests_again not")
endif()
if(NOT CMAKE_CROSSCOMPILING)
    add_test(NAME outside.AnImageTakesItsPrefixAndLimit
             COMMAND "${CMAKE_COMMAND}" -DCTEST=${CMAKE_CTEST_COMMAND} -DCONFIG=$<CONFIG>
                     -DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR} -P "${CMAKE_CURRENT_SOURCE_DIR}/check_options.cmake")
endif()

# What must not compile.
catenae_add_compile_fail_cases(outside DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/compile_fail" LINK_LIBRARIES outside)

# What must and must not link: its compiled function at each level, into a probe at each level.
foreach(_level IN ITEMS boundary audit)
    add_library(outside_at_${_level} OBJECT EXCLUDE_FROM_ALL src/spectrum.cpp src/trim.cpp)
    target_link_libraries(outside_at_${_level} PRIVATE catenae_link_headers_${_level} outside_headers
                                                       catenae::library_warnings)
endforeach()
foreach(_object IN ITEMS boundary audit)
    foreach(_image IN ITEMS boundary audit)
        set(_expect)
        if(NOT _object STREQUAL _image)
            # GNU ld, lld and ld64 print the demangled name, MSVC's linker the decorated one too.
            set(_expect EXPECT "outside::${_image}::trim_word|trim_word@${_image}@outside")
        endif()
        catenae_add_link_case(outside_link_${_object}_into_${_image}
                              SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/link/calls_trim_word.cpp" LEVEL ${_image}
                              LINK_LIBRARIES outside_headers outside_at_${_object} ${_expect}
                              NAME link.outside.${_object}_into_${_image})
    endforeach()
endforeach()

# And across the FFT back ends: its answer by a transform, built with the build's, into a probe built
# with the build's or with every one left out. The second is refused, the probe's back ends in the
# missing name; a build whose back ends are none already has nothing to tell apart.
list(SUBLIST CATENAE_TESTING_CONFIGURATION 0 4 _fft)
if(NOT _fft STREQUAL "CATENAE_FFT_NONE;CATENAE_FFT_NONE;CATENAE_FFT_NONE;CATENAE_FFT_NONE")
    catenae_add_link_core(outside_fftnone LEVEL boundary FFT_NONE)
    foreach(_image IN ITEMS boundary outside_fftnone)
        set(_expect)
        if(_image STREQUAL "outside_fftnone")
            set(_word fft_none_none_none_none)
            set(_expect EXPECT "outside::boundary::${_word}::spectrum_scratch|spectrum_scratch@${_word}@boundary@outside")
        endif()
        catenae_add_link_case(outside_link_spectrum_into_${_image}
                              SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/link/calls_spectrum_word.cpp" LEVEL ${_image}
                              LINK_LIBRARIES outside_headers outside_at_boundary ${_expect}
                              NAME link.outside.spectrum_into_${_image})
    endforeach()
endif()
