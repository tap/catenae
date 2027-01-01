# Copyright 2026 Timothy Place
#
# A library built on catenae, as anyone's would be: a project of its own, `outside`, that
# adds a catenae checkout as a subdirectory and is tested with the test support catenae offers
# (cmake/catenae_testing.cmake). catenae's battery configures, builds and tests it
# (tests/CMakeLists.txt, consumer.BuildsAndPassesItsTests), so that the offer is tried as such a
# library meets it without catenae naming one. It holds four stages and an analyzer in a namespace
# of its own, opened with the check level's word, beside functions of the names catenae's templates
# call (include/outside/names.h), and a function that answers by a transform in a second, opened
# with the FFT back ends'; its battery on an image catenae_add_test_image() makes, its stages in the
# bands of a catenae multiband among it; four compile-fail cases; and link cases that show its
# compiled functions, which take no type of catenae's, built at one level, or for one choice of back
# ends, do not link into an image built at the other or for another.
cmake_minimum_required(VERSION 3.25)
project(outside LANGUAGES CXX)

set(CATENAE_ROOT "" CACHE PATH "the catenae checkout this library is built on")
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
catenae_add_test_image(outside_tests SOURCES tests/test_crossings.cpp tests/test_multiband.cpp tests/test_names.cpp
                                             tests/test_response.cpp tests/test_rows.cpp tests/test_scrub.cpp tests/test_settle.cpp tests/test_trim.cpp)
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

# What must not compile, a result the analyzer's harness cannot compare among them.
catenae_add_compile_fail_cases(outside DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/compile_fail"
                               LINK_LIBRARIES outside catenae::test_support)
# Two of the cases print the text of a "// Never: " line, or have two such lines: each one's test
# passes only on the runner's refusal, whose words a message may break into lines.
string(REPLACE " " "[ \r\n]+" _never_printed "failed, but with 'outside: the words refused' too")
string(REPLACE " " "[ \r\n]+" _never_twice "has 2 '// Never: ' lines, not one")
set_tests_properties(compile_fail.never_printed PROPERTIES PASS_REGULAR_EXPRESSION "${_never_printed}")
set_tests_properties(compile_fail.never_twice PROPERTIES PASS_REGULAR_EXPRESSION "${_never_twice}")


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

# Its C ABI, on a host: a manifest of its own expanded by catenae's machinery under the prefix
# outside_c_ (capi/), catenae's library functions compiled for it, into a shared target of its own;
# a C11 caller runs its entry, and catenae's notebook bridge loads it by its prefix.
if(NOT CMAKE_CROSSCOMPILING)
    enable_language(C)
    add_library(outside_c SHARED capi/halved.cpp "${CATENAE_ROOT}/capi/catenae_c.cpp")
    target_include_directories(outside_c PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/capi" "${CATENAE_ROOT}/capi")
    target_link_libraries(outside_c PRIVATE outside catenae::trap_handler catenae::test_warnings catenae::contraction)
    target_compile_definitions(outside_c PRIVATE CATENAE_C_BUILDING_SHARED "CATENAE_C_HEADER=\"outside_c.h\""
                                                 CATENAE_C_LIBRARY_PREFIX=outside_c_
                                                 CATENAE_C_LIBRARY_MANIFEST=OUTSIDE_C_MANIFEST
                                                 "CATENAE_C_LIBRARY_NAME=\"outside\"")
    set_target_properties(outside_c PROPERTIES CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
    add_executable(outside_c_consumer capi/consumer.c)
    set_target_properties(outside_c_consumer PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_compile_definitions(outside_c_consumer PRIVATE CATENAE_C_USING_SHARED)
    target_link_libraries(outside_c_consumer PRIVATE outside_c)
    if(MSVC)
        target_compile_options(outside_c_consumer PRIVATE /W4 /WX)
        add_custom_command(TARGET outside_c_consumer PRE_LINK COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                           "$<TARGET_FILE:outside_c>" "$<TARGET_FILE_DIR:outside_c_consumer>")
    else()
        target_compile_options(outside_c_consumer PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME outside.ItsCAbiRunsFromC COMMAND outside_c_consumer)
    set_tests_properties(outside.ItsCAbiRunsFromC PROPERTIES PASS_REGULAR_EXPRESSION "OUTSIDE_C ok=1")
    # Its entries against its own chains, run beside the shared target, so with a handler of its own.
    catenae_add_test_image(outside_capi_tests SOURCES tests/test_capi.cpp tests/test_names_capi.cpp OWN_HANDLER)
    target_link_libraries(outside_capi_tests PRIVATE outside_c outside catenae::trap_handler)
    target_compile_definitions(outside_capi_tests PRIVATE CATENAE_C_USING_SHARED)
    if(WIN32)
        # Its tests find the DLL beside them: discovery runs them at build time.
        add_custom_command(TARGET outside_capi_tests PRE_LINK COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                           "$<TARGET_FILE:outside_c>" "$<TARGET_FILE_DIR:outside_capi_tests>")
    endif()
    # And through catenae's notebook bridge, where a Python with numpy is found and the target is
    # not built with a sanitizer, whose runtime a Python does not load first.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND AND NOT CMAKE_CXX_FLAGS MATCHES "-fsanitize")
        execute_process(COMMAND ${Python3_EXECUTABLE} -c "import numpy" RESULT_VARIABLE outside_numpy
                        OUTPUT_QUIET ERROR_QUIET)
        if(outside_numpy EQUAL 0)
            add_test(NAME outside.ItsCAbiRunsFromPython
                     COMMAND ${Python3_EXECUTABLE} "${CMAKE_CURRENT_SOURCE_DIR}/capi/bridge.py" "${CATENAE_ROOT}"
                             $<TARGET_FILE:outside_c>)
            set_tests_properties(outside.ItsCAbiRunsFromPython PROPERTIES PASS_REGULAR_EXPRESSION "OUTSIDE_PY ok=1")
        endif()
    endif()
endif()

# Its size and stack probe, on the Cortex-M legs, measured by catenae's scripts/ceilings.py over this
# project's workshop.toml as a second tree: built as catenae's probes are, its libraries and catenae's
# with the frames and call graphs GCC writes, and the image checked by catenae's link gate too.
if(CMAKE_SYSTEM_NAME STREQUAL "Generic" AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm"
   AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    if(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "mps2-an386")
        set(_outside_key m4-softfp)
        if(CATENAE_M4_FPU)
            set(_outside_key m4f)
        endif()
    elseif(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "mps2-an505")
        set(_outside_key m33)
    elseif(CMAKE_CROSSCOMPILING_EMULATOR MATCHES "mps3-an547")
        set(_outside_key m55)
    else()
        message(FATAL_ERROR "outside: no key of catenae's ceilings for '${CMAKE_CROSSCOMPILING_EMULATOR}'")
    endif()
    set(_outside_stack_info -fstack-usage -fcallgraph-info=su)
    target_compile_options(outside PRIVATE ${_outside_stack_info})
    target_compile_options(catenae PRIVATE ${_outside_stack_info})
    foreach(_kind IN ITEMS probe stack)
        add_executable(outside_${_kind}_trim probe/trim_probe.cpp)
        target_link_libraries(outside_${_kind}_trim PRIVATE outside catenae::trap_handler catenae::test_warnings)
        target_include_directories(outside_${_kind}_trim PRIVATE "${CATENAE_ROOT}/tools/probe")
    endforeach()
    target_compile_definitions(outside_probe_trim PRIVATE CATENAE_PROBE_STACK=0)
    target_link_options(outside_probe_trim PRIVATE "LINKER:-Map=$<TARGET_FILE:outside_probe_trim>.map")
    target_compile_definitions(outside_stack_trim PRIVATE CATENAE_PROBE_STACK=1)
    target_compile_options(outside_stack_trim PRIVATE ${_outside_stack_info})
    add_test(NAME outside.ProbesAreMeasured
             COMMAND ${Python3_EXECUTABLE} "${CATENAE_ROOT}/scripts/ceilings.py" measure
                     --root "${CMAKE_CURRENT_SOURCE_DIR}" --key ${_outside_key} --build-dir "${CMAKE_BINARY_DIR}"
                     --ceilings "${CMAKE_CURRENT_BINARY_DIR}/ceilings.json" --update)
    add_test(NAME outside.ProbeHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} "${CATENAE_ROOT}/scripts/link_gate.py" $<TARGET_FILE:outside_probe_trim>)
endif()
