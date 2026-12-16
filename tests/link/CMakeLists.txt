# Copyright 2026 Timothy Place
#
# The link tests of PLAN.md section 3.4. The compiled core and the trapping handler are built
# again in three configurations: each check level with the build's FFT back ends, by
# cmake/catenae_testing.cmake, and boundary with every FFT left out (`fftnone`), here. Five probes:
#
#   calls_core         calls catenae::version(): the compiled core
#   runtime_check      holds a check of a run-time value: references check_failed
#   compile_time_only  every check it has is evaluated while compiling: references nothing
#   calls_transform    runs a float transform: the compiled core's FFT
#   handler_returns    defines a handler that returns, and fails a check: run, it must be stopped
#
# Each of the first three is linked against the core and handler of each check level, and the
# compile-time probe against nothing at all. A probe that references the core or the handler
# links only at its own level, and fails at the other naming the missing symbol, its level in
# its name; the compile-time probe links everywhere. Across the FFT choices only the transforms
# differ (CAT-ABI-002): the core-calling probe links against a core with other choices, and the
# transform-calling one links against its own and fails against the other, the back ends in the
# missing symbol's name. On the bare-metal legs this is the build's -Os and --gc-sections
# (cmake/arm-cortex-*.cmake).
set(_catenae_link_levels boundary audit)
# The cores at each level are cmake/catenae_testing.cmake's; boundary with every FFT left out is
# this battery's alone.
catenae_add_link_core(fftnone LEVEL boundary FFT_NONE)

# catenae_link_case(<probe> <probe level> <against: a level, or none> <regex, or empty to link>)
function(catenae_link_case probe level against regex)
    set(_expect)
    if(regex)
        set(_expect EXPECT "${regex}")
    endif()
    catenae_add_link_case(catenae_link_${probe}_${level}_${against} SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/${probe}.cpp"
                          LEVEL ${level} AGAINST ${against} ${_expect}
                          NAME link.${probe}.${level}_against_${against})
endfunction()

foreach(_level IN LISTS _catenae_link_levels)
    foreach(_against IN LISTS _catenae_link_levels)
        if(_level STREQUAL _against)
            catenae_link_case(calls_core ${_level} ${_against} "")
            catenae_link_case(runtime_check ${_level} ${_against} "")
        else()
            # GNU ld, lld and ld64 print the demangled name, MSVC's linker the decorated one too.
            catenae_link_case(calls_core ${_level} ${_against}
                              "catenae::${_level}::version|version@${_level}@catenae")
            catenae_link_case(runtime_check ${_level} ${_against}
                              "catenae::${_level}::check_failed|check_failed@${_level}@catenae")
        endif()
        catenae_link_case(compile_time_only ${_level} ${_against} "")
    endforeach()
    catenae_link_case(compile_time_only ${_level} none "")
endforeach()

# A handler that returns (CAT-CHECK-006): the probe, with its own handler in place of the
# trapping one, is built at each level and run, and must be stopped behind the handler. Run on a
# host only: under an emulator the trap is the emulator's to report. The test names the
# directory the program is built into, not $<TARGET_FILE>: CTest (CMake 4) takes a target's file
# in a test's command as a file that must exist before the test starts, and this one is built by
# the test.
if(NOT CMAKE_CROSSCOMPILING)
    foreach(_level IN LISTS _catenae_link_levels)
        set(_target catenae_link_handler_returns_${_level})
        add_executable(${_target} EXCLUDE_FROM_ALL "${CMAKE_CURRENT_SOURCE_DIR}/handler_returns.cpp")
        target_link_libraries(${_target} PRIVATE catenae_link_headers_${_level} catenae_test_warnings
                                                 catenae_no_exceptions)
        add_test(NAME link.handler_returns.${_level}_is_stopped
                 COMMAND "${CMAKE_COMMAND}" -DBUILD_DIR=${CMAKE_BINARY_DIR} -DTARGET=${_target} -DCONFIG=$<CONFIG>
                         -DPROGRAM_DIR=${CMAKE_CURRENT_BINARY_DIR}
                         -P "${PROJECT_SOURCE_DIR}/tests/support/expect_trap.cmake")
        set_tests_properties(link.handler_returns.${_level}_is_stopped PROPERTIES
            LABELS link RESOURCE_LOCK catenae_build_tree TIMEOUT 300)
    endforeach()
endif()

# Across the FFT choices: what is not a transform does not carry them, and links either way.
catenae_link_case(calls_core fftnone fftnone "")
catenae_link_case(calls_core boundary fftnone "")
catenae_link_case(calls_core fftnone boundary "")
# A transform's name carries this build's back ends (catenae/namespace.h): it links against its
# own core, and not against one built with other choices.
if(NOT CATENAE_FFT_F32 STREQUAL "none")
    set(_tag "fft_${CATENAE_FFT_F32}_${CATENAE_FFT_F64}_${CATENAE_FFT_Q15}_${CATENAE_FFT_Q31}")
    catenae_link_case(calls_transform boundary boundary "")
    catenae_link_case(calls_transform boundary fftnone "${_tag}")
endif()
