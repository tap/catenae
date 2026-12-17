# Copyright 2026 Timothy Place
#
# The test support catenae offers a project that builds it (PLAN.md D66): what its own battery is
# built with, for a library written on catenae to test itself the same way. Each piece is public
# and provisional, outside the freeze of the public surface, and has had one consumer
# (tests/consumer). It is here where CATENAE_TEST_SUPPORT is on: catenae's battery turns it on,
# and a project that adds catenae as a subdirectory sets it before doing so.
#
#   catenae::test_support         the generic harness and the instruments
#                                 (tests/support/catenae_test/, included as "catenae_test/...")
#   catenae::check_trap           the battery's check_failed, which returns to a test that
#                                 expected the check (catenae_test/check_trap.h)
#   catenae_add_test_image()      an image of GoogleTest tests on any leg
#   catenae_add_compile_fail_cases()  a directory of sources, each of which must not compile
#   catenae_link_headers_<level>  catenae's headers at a check level, `boundary` or `audit`, and
#   catenae_link_core_<level>     its compiled core and trapping handler at that level, built
#   catenae_link_handler_<level>  only when a case links them
#   catenae_add_link_case()       a program that must link, or must fail to, at a level
#
# The flags catenae builds with are targets of their own, whether or not this is included
# (cmake/catenae_flags.cmake and catenae_warnings.cmake): catenae::no_exceptions,
# catenae::contraction, catenae::warnings, catenae::library_warnings and catenae::test_warnings.
#
# GoogleTest is the including project's where it defines GTest::gtest first; otherwise it is
# fetched here at the commit catenae pins, as a system dependency, so the warning sets stay on
# the code that includes it.
include_guard(GLOBAL)
include(FetchContent)
include(GoogleTest)

# catenae's tree, and where this module writes what it generates: the functions below are called
# from the including project's directories, where the PROJECT_ and CMAKE_CURRENT_ paths are not
# catenae's.
get_filename_component(CATENAE_TESTING_ROOT "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
set(CATENAE_TESTING_ROOT "${CATENAE_TESTING_ROOT}" CACHE INTERNAL "catenae's source tree, for its test support")
set(CATENAE_TESTING_BINARY_DIR "${CMAKE_CURRENT_BINARY_DIR}/testing" CACHE INTERNAL
    "where catenae's test support writes what it generates")
# The build's own configuration, which a core at another level keeps but for its level.
set(CATENAE_TESTING_CONFIGURATION
    "${CATENAE_FFT_F32_VALUE};${CATENAE_FFT_F64_VALUE};${CATENAE_FFT_Q15_VALUE};${CATENAE_FFT_Q31_VALUE};${CATENAE_FLUSH_TO_ZERO_VALUE}"
    CACHE INTERNAL "the FFT back ends and the flush-to-zero setting of catenae's build")

if(NOT CATENAE_BARE_METAL)
    find_package(Threads QUIET)
endif()
if(CATENAE_BARE_METAL)
    # Value-checked feature macros only: GTEST_HAS_DEATH_TEST is tested with #ifdef in gtest
    # 1.14, so it must stay undefined (no GTEST_OS_* is detected on bare metal). Here for
    # GoogleTest's own sources; catenae::test_support carries them to an image's.
    set(_catenae_gtest_bare_metal GTEST_HAS_POSIX_RE=0 GTEST_HAS_STREAM_REDIRECTION=0 GTEST_HAS_FILE_SYSTEM=0)
    add_compile_definitions(${_catenae_gtest_bare_metal})
endif()
if(NOT TARGET GTest::gtest)
    if(NOT Threads_FOUND)
        set(gtest_disable_pthreads ON CACHE BOOL "" FORCE)
    endif()
    FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        # Commit pin, not the movable tag: DspTap's pin, v1.14.0.
        GIT_TAG f8d7d77c06936315286eb55f8de22cd23c188571 # v1.14.0
        SYSTEM)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(BUILD_GMOCK OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
endif()

# The generic harness and the instruments, and apart from them the check trap, the battery's
# check_failed, which returns to a test that expected the check. Object libraries: an image gets
# their objects whole, as if the sources were its own, so the trap's definition is linked
# whether or not anything names it.
add_library(catenae_test_support OBJECT "${CATENAE_TESTING_ROOT}/tests/support/catenae_test/floating_point.cpp")
add_library(catenae::test_support ALIAS catenae_test_support)
target_include_directories(catenae_test_support PUBLIC "${CATENAE_TESTING_ROOT}/tests/support")
target_link_libraries(catenae_test_support PUBLIC catenae::catenae GTest::gtest PRIVATE catenae_test_warnings
                                                                                        catenae_contraction)
if(CATENAE_BARE_METAL)
    target_compile_definitions(catenae_test_support PUBLIC ${_catenae_gtest_bare_metal})
endif()
add_library(catenae_check_trap OBJECT "${CATENAE_TESTING_ROOT}/tests/support/catenae_test/check_trap.cpp")
add_library(catenae::check_trap ALIAS catenae_check_trap)
target_link_libraries(catenae_check_trap PUBLIC catenae_test_support PRIVATE catenae_test_warnings catenae_contraction)

# catenae_add_test_image(<target> SOURCES <src>... [OWN_HANDLER] [MAIN_FILTER <gtest filter>]
#                        [LABELS <label>...] [TIMEOUT <s>] [EMULATED_TIMEOUT <s>]
#                        [TEST_PREFIX <prefix>] [NOT_ON_SITE])
#
# An executable of GoogleTest tests over catenae, catenae::test_support and catenae::check_trap,
# built with contraction off and the test warning set, as catenae's battery is. OWN_HANDLER
# leaves the trap out, for an image that links a check_failed of its own. Hosted, it links GoogleTest's main and
# its tests are registered one by one (under the toolchain's emulator on Hexagon). On bare metal
# (CATENAE_BARE_METAL, set by the cmake/arm-cortex-*.cmake toolchains) there is no argv and
# semihosting does not reliably carry an exit code, so the image gets tests/bare_metal_main.cpp,
# runs its whole selection in one process and is ONE CTest test judged on what it prints: PASS on
# "CATENAE_TESTS_COMPLETE rc=0 ...", FAIL on GoogleTest's "[  FAILED  ]" or on the
# "CATENAE_TESTS_FAULT" a fault handler prints.
#
# MAIN_FILTER is a gtest filter applied only on bare metal, default "*". It is negative by policy
# ("*-suite.Test"): a positive filter would silently drop every suite added later. A skipped test
# fails the run on the target: exclude it by name instead. Under an emulator the image is built
# with CATENAE_TEST_EMULATED, so a test may stride through a sweep and say where it does.
#
# TIMEOUT is each hosted test's limit, 300 s by default and 900 s in a build under a sanitizer;
# EMULATED_TIMEOUT the bare-metal image's, 1,200 s by default. TEST_PREFIX goes before each hosted
# test's name, for an image built from another's sources (CTest keeps the first test of a name),
# and NOT_ON_SITE keeps the image off the list the site runs (the CATENAE_TEST_IMAGES property).
function(catenae_add_test_image target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "OWN_HANDLER;NOT_ON_SITE" "MAIN_FILTER;TIMEOUT;EMULATED_TIMEOUT;TEST_PREFIX"
                          "SOURCES;LABELS")
    if(arg_UNPARSED_ARGUMENTS)
        message(FATAL_ERROR "catenae_add_test_image(${target}): unknown arguments '${arg_UNPARSED_ARGUMENTS}'")
    endif()
    # GoogleTest's module keeps the path of its discovery script in a variable of the directory
    # that included it, so it is included again here, where the caller's directory may not have.
    include(GoogleTest)
    if(NOT arg_SOURCES)
        message(FATAL_ERROR "catenae_add_test_image(${target}): SOURCES is required")
    endif()
    add_executable(${target} ${arg_SOURCES})
    # The numeric contracts are pinned at contraction off: the compiled core is built so, and the
    # header templates are tested so; a consumer's own flags are its own.
    target_link_libraries(${target} PRIVATE catenae::catenae catenae::test_support catenae_test_warnings
                                            catenae_contraction)
    if(NOT arg_OWN_HANDLER)
        target_link_libraries(${target} PRIVATE catenae::check_trap)
    endif()
    # MSVC's object format holds 65,279 sections unless told otherwise (C1128), and a typed battery
    # over many chain types passes that.
    if(MSVC)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/bigobj>")
    endif()
    # Under an emulator (the QEMU legs, Hexagon) an exhaustive sweep that takes a second natively
    # takes minutes: a test may stride through it there, and says so where it does.
    if(CMAKE_CROSSCOMPILING)
        target_compile_definitions(${target} PRIVATE CATENAE_TEST_EMULATED=1)
    endif()
    if(CATENAE_BARE_METAL)
        target_sources(${target} PRIVATE "${CATENAE_TESTING_ROOT}/tests/bare_metal_main.cpp")
        if(arg_MAIN_FILTER)
            target_compile_definitions(${target} PRIVATE "CATENAE_BARE_METAL_FILTER=\"${arg_MAIN_FILTER}\"")
        endif()
        # CTest prepends CMAKE_CROSSCOMPILING_EMULATOR (the toolchain's qemu line) to a target-name
        # COMMAND. A fault exits in seconds through the marker. CI runs four images at once, and
        # the soft-float M4's slowest then takes 500 s or more. An image whose own runs come near
        # the limit gives one of its own.
        if(NOT arg_EMULATED_TIMEOUT)
            set(arg_EMULATED_TIMEOUT 1200)
        endif()
        add_test(NAME ${target}_emulated COMMAND ${target})
        set_tests_properties(${target}_emulated PROPERTIES
            PASS_REGULAR_EXPRESSION "CATENAE_TESTS_COMPLETE rc=0 "
            FAIL_REGULAR_EXPRESSION "\\[  FAILED  \\];CATENAE_TESTS_FAULT"
            TIMEOUT ${arg_EMULATED_TIMEOUT})
        if(arg_LABELS)
            set_tests_properties(${target}_emulated PROPERTIES LABELS "${arg_LABELS}")
        endif()
    else()
        target_link_libraries(${target} PRIVATE GTest::gtest_main)
        if(NOT arg_NOT_ON_SITE)
            set_property(GLOBAL APPEND PROPERTY CATENAE_TEST_IMAGES ${target})
        endif()
        # Under a sanitizer every test may take 900 s: catenae's reverb_plate.
        # WholeBusShiftHoldsMoreRunawayThanDryOnly takes 25.4 s natively, took 259.6 s under TSan four
        # at a time (run 49005095280) and passed 300 s beside several feeds' rows (run 49031520026).
        if(NOT arg_TIMEOUT)
            if(CMAKE_CXX_FLAGS MATCHES "-fsanitize=" OR CATENAE_REALTIME_SANITIZER)
                set(arg_TIMEOUT 900)
            else()
                set(arg_TIMEOUT 300)
            endif()
        endif()
        set(_props TIMEOUT ${arg_TIMEOUT})
        if(arg_LABELS)
            list(APPEND _props LABELS "${arg_LABELS}")
        endif()
        gtest_discover_tests(${target} DISCOVERY_TIMEOUT 120 TEST_PREFIX "${arg_TEST_PREFIX}" PROPERTIES ${_props})
    endif()
endfunction()

# The test that builds one target of this build tree and judges it (catenae_expect_build.cmake).
# One lock keeps two builds of the tree apart.
function(_catenae_add_build_test name target)
    add_test(NAME ${name}
             COMMAND "${CMAKE_COMMAND}" -DBUILD_DIR=${CMAKE_BINARY_DIR} -DTARGET=${target} -DCONFIG=$<CONFIG> ${ARGN}
                     -P "${CATENAE_TESTING_ROOT}/cmake/catenae_expect_build.cmake")
    set_tests_properties(${name} PROPERTIES RESOURCE_LOCK catenae_build_tree TIMEOUT 300)
endfunction()

# catenae_add_compile_fail_cases(<prefix> DIRECTORY <dir> [INCLUDE_DIRECTORIES <dir>...]
#                                [LINK_LIBRARIES <target>...])
#
# Each source of <dir> is a case: it must not compile, and must fail with the message on its
# "// Expect: " line, a regex. Each also compiles as its own control, with CATENAE_CF_CONTROL
# defined, in the ordinary build, so that a case fails for the reason it names and no other. A
# "// Compilers: " line lists the CMAKE_CXX_COMPILER_IDs a case is for (without one it is for
# all), and a "// Requires: " line pairs of a variable and its value this build must have
# (`CATENAE_FFT_F32=cmsis`). A case is the target <prefix>_cf_<name>, outside the default build,
# and the CTest test compile_fail.<name>, labelled compile_fail; the controls are
# <prefix>_cf_controls. Each compiles over catenae with the test warning set, <dir> and the
# directories given on its include path.
function(catenae_add_compile_fail_cases prefix)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "DIRECTORY" "INCLUDE_DIRECTORIES;LINK_LIBRARIES")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_DIRECTORY)
        message(FATAL_ERROR "catenae_add_compile_fail_cases(${prefix} DIRECTORY <dir> ...): '${arg_UNPARSED_ARGUMENTS}'")
    endif()
    get_filename_component(_dir "${arg_DIRECTORY}" ABSOLUTE)
    file(GLOB _cases CONFIGURE_DEPENDS "${_dir}/*.cpp")
    list(SORT _cases)
    set(_controls)
    foreach(_case IN LISTS _cases)
        get_filename_component(_name "${_case}" NAME_WE)
        file(STRINGS "${_case}" _compilers REGEX "^// Compilers: ")
        if(_compilers)
            string(REGEX REPLACE "^// Compilers: " "" _compilers "${_compilers}")
            separate_arguments(_compilers)
            if(NOT CMAKE_CXX_COMPILER_ID IN_LIST _compilers)
                continue()
            endif()
        endif()
        file(STRINGS "${_case}" _requires REGEX "^// Requires: ")
        if(_requires)
            string(REGEX REPLACE "^// Requires: " "" _requires "${_requires}")
            separate_arguments(_requires)
            set(_skip FALSE)
            foreach(_pair IN LISTS _requires)
                string(REPLACE "=" ";" _pair "${_pair}")
                list(GET _pair 0 _var)
                list(GET _pair 1 _value)
                if(NOT "${${_var}}" STREQUAL "${_value}")
                    set(_skip TRUE)
                endif()
            endforeach()
            if(_skip)
                continue()
            endif()
        endif()
        list(APPEND _controls "${_case}")
        add_library(${prefix}_cf_${_name} OBJECT EXCLUDE_FROM_ALL "${_case}")
        target_include_directories(${prefix}_cf_${_name} PRIVATE "${_dir}" ${arg_INCLUDE_DIRECTORIES})
        target_link_libraries(${prefix}_cf_${_name} PRIVATE catenae::catenae catenae_test_warnings ${arg_LINK_LIBRARIES})
        # A case does not compile, so it stays out of the compile database a tidy gate reads; its
        # control is there in its place.
        set_target_properties(${prefix}_cf_${_name} PROPERTIES EXPORT_COMPILE_COMMANDS OFF)
        _catenae_add_build_test(compile_fail.${_name} ${prefix}_cf_${_name} -DEXPECT_FILE=${_case})
        set_tests_properties(compile_fail.${_name} PROPERTIES LABELS compile_fail)
    endforeach()
    if(_controls)
        add_library(${prefix}_cf_controls OBJECT ${_controls})
        target_include_directories(${prefix}_cf_controls PRIVATE "${_dir}" ${arg_INCLUDE_DIRECTORIES})
        target_compile_definitions(${prefix}_cf_controls PRIVATE CATENAE_CF_CONTROL)
        target_link_libraries(${prefix}_cf_controls PRIVATE catenae::catenae catenae_test_warnings ${arg_LINK_LIBRARIES})
    endif()
endfunction()

# catenae_add_link_core(<config> LEVEL <boundary|audit> [FFT_NONE])
#
# catenae built again at a check level, beside the build's own: catenae_link_headers_<config>,
# an interface target of its headers with a catenae/config.h of that level; catenae_link_core_<config>,
# its compiled core; and catenae_link_handler_<config>, the trapping handler. The core and the
# handler are outside the default build, built when a case links them. FFT_NONE leaves every
# FFT out of the configuration. This module makes `boundary` and `audit`, each with the build's
# FFT back ends.
function(catenae_add_link_core config)
    cmake_parse_arguments(PARSE_ARGV 1 arg "FFT_NONE" "LEVEL" "")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_LEVEL MATCHES "^(boundary|audit)$")
        message(FATAL_ERROR "catenae_add_link_core(${config} LEVEL <boundary|audit> [FFT_NONE])")
    endif()
    string(TOUPPER "CATENAE_CHECKS_${arg_LEVEL}" CATENAE_CHECKS_VALUE)
    list(GET CATENAE_TESTING_CONFIGURATION 0 CATENAE_FFT_F32_VALUE)
    list(GET CATENAE_TESTING_CONFIGURATION 1 CATENAE_FFT_F64_VALUE)
    list(GET CATENAE_TESTING_CONFIGURATION 2 CATENAE_FFT_Q15_VALUE)
    list(GET CATENAE_TESTING_CONFIGURATION 3 CATENAE_FFT_Q31_VALUE)
    list(GET CATENAE_TESTING_CONFIGURATION 4 CATENAE_FLUSH_TO_ZERO_VALUE)
    if(arg_FFT_NONE)
        foreach(_type IN ITEMS F32 F64 Q15 Q31)
            set(CATENAE_FFT_${_type}_VALUE CATENAE_FFT_NONE)
        endforeach()
    endif()
    set(CATENAE_CONFIG_WRITER "CMake (cmake/catenae_testing.cmake)")
    set(_include "${CATENAE_TESTING_BINARY_DIR}/${config}/include")
    configure_file("${CATENAE_TESTING_ROOT}/tools/config/config.h.in" "${_include}/catenae/config.h" @ONLY)

    add_library(catenae_link_headers_${config} INTERFACE)
    target_include_directories(catenae_link_headers_${config} INTERFACE "${_include}" "${CATENAE_TESTING_ROOT}/include")
    target_compile_features(catenae_link_headers_${config} INTERFACE cxx_std_17)

    file(GLOB _sources CONFIGURE_DEPENDS "${CATENAE_TESTING_ROOT}/src/*.cpp")
    add_library(catenae_link_core_${config} STATIC EXCLUDE_FROM_ALL ${_sources})
    target_include_directories(catenae_link_core_${config} PRIVATE "${_include}" "${CATENAE_TESTING_ROOT}/include")
    target_link_libraries(catenae_link_core_${config} PRIVATE catenae_library_warnings catenae_no_exceptions
                                                              catenae_constexpr)
    if(NOT arg_FFT_NONE)
        catenae_use_fft_backends(catenae_link_core_${config})
    endif()
    add_library(catenae_link_handler_${config} OBJECT EXCLUDE_FROM_ALL
                "${CATENAE_TESTING_ROOT}/src/handler/trap.cpp")
    target_include_directories(catenae_link_handler_${config} PRIVATE "${_include}" "${CATENAE_TESTING_ROOT}/include")
    target_link_libraries(catenae_link_handler_${config} PRIVATE catenae_library_warnings catenae_no_exceptions)
endfunction()

catenae_add_link_core(boundary LEVEL boundary)
catenae_add_link_core(audit LEVEL audit)

# catenae_add_link_case(<target> SOURCES <src>... LEVEL <config> [AGAINST <config>|none]
#                       [LINK_LIBRARIES <target>...] [EXPECT <regex>] [NAME <test>])
#
# A program built over catenae's headers at <config>'s level, linked against the core and handler
# of AGAINST (none, the default: against nothing of catenae's) and the targets given, such as an
# object library of the calling project built at a level. With no EXPECT it must link; with one it
# must fail to, and the build's output must match the regex, a missing name's level in it. Its
# CTest test, labelled link, is NAME, by default link.<target>. Outside the default build.
function(catenae_add_link_case target)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "LEVEL;AGAINST;EXPECT;NAME" "SOURCES;LINK_LIBRARIES")
    if(arg_UNPARSED_ARGUMENTS OR NOT arg_SOURCES OR NOT arg_LEVEL)
        message(FATAL_ERROR "catenae_add_link_case(${target} SOURCES <src>... LEVEL <config> ...): "
                            "'${arg_UNPARSED_ARGUMENTS}'")
    endif()
    if(NOT arg_AGAINST)
        set(arg_AGAINST none)
    endif()
    if(NOT arg_NAME)
        set(arg_NAME link.${target})
    endif()
    add_executable(${target} EXCLUDE_FROM_ALL ${arg_SOURCES})
    target_link_libraries(${target} PRIVATE catenae_link_headers_${arg_LEVEL} catenae_test_warnings catenae_no_exceptions
                                            ${arg_LINK_LIBRARIES})
    if(NOT arg_AGAINST STREQUAL "none")
        target_link_libraries(${target} PRIVATE catenae_link_core_${arg_AGAINST} catenae_link_handler_${arg_AGAINST})
    endif()
    if(arg_EXPECT)
        _catenae_add_build_test(${arg_NAME} ${target} "-DEXPECT_REGEX=${arg_EXPECT}")
    else()
        _catenae_add_build_test(${arg_NAME} ${target} -DEXPECT_SUCCESS=ON)
    endif()
    set_tests_properties(${arg_NAME} PROPERTIES LABELS link)
endfunction()
