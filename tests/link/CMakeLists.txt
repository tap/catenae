# Copyright 2026 Timothy Place
#
# The link tests of PLAN.md section 3.4. The compiled core and the trapping handler are built
# again here in three configurations: each check level with the default FFT back ends, and
# boundary with every FFT left out (`fftnone`). Five probes, and a sixth whose objects are scanned
# (no heap, below):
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
file(GLOB _catenae_link_core_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/*.cpp")
set(_catenae_link_levels boundary audit)
set(_catenae_link_configs boundary audit fftnone)

foreach(_config IN LISTS _catenae_link_configs)
    set(_level ${_config})
    set(_fft_f32 ${CATENAE_FFT_F32_VALUE})
    set(_fft_f64 ${CATENAE_FFT_F64_VALUE})
    set(_fft_q15 ${CATENAE_FFT_Q15_VALUE})
    set(_fft_q31 ${CATENAE_FFT_Q31_VALUE})
    if(_config STREQUAL "fftnone")
        set(_level boundary)
        foreach(_type IN ITEMS F32 F64 Q15 Q31)
            set(CATENAE_FFT_${_type}_VALUE CATENAE_FFT_NONE)
        endforeach()
    endif()
    string(TOUPPER "CATENAE_CHECKS_${_level}" CATENAE_CHECKS_VALUE)
    set(CATENAE_CONFIG_WRITER "CMake (tests/link)")
    configure_file("${PROJECT_SOURCE_DIR}/tools/config/config.h.in"
                   "${CMAKE_CURRENT_BINARY_DIR}/${_config}/include/catenae/config.h" @ONLY)
    set(CATENAE_FFT_F32_VALUE ${_fft_f32})
    set(CATENAE_FFT_F64_VALUE ${_fft_f64})
    set(CATENAE_FFT_Q15_VALUE ${_fft_q15})
    set(CATENAE_FFT_Q31_VALUE ${_fft_q31})
    set(_include "${CMAKE_CURRENT_BINARY_DIR}/${_config}/include" "${PROJECT_SOURCE_DIR}/include")

    add_library(catenae_link_core_${_config} STATIC EXCLUDE_FROM_ALL ${_catenae_link_core_sources})
    target_include_directories(catenae_link_core_${_config} PRIVATE ${_include})
    target_link_libraries(catenae_link_core_${_config} PRIVATE catenae_library_warnings catenae_no_exceptions
                                                          catenae_constexpr)
    if(NOT _config STREQUAL "fftnone")
        catenae_use_fft_backends(catenae_link_core_${_config})
    endif()
    add_library(catenae_link_handler_${_config} OBJECT EXCLUDE_FROM_ALL "${PROJECT_SOURCE_DIR}/src/handler/trap.cpp")
    target_include_directories(catenae_link_handler_${_config} PRIVATE ${_include})
    target_link_libraries(catenae_link_handler_${_config} PRIVATE catenae_library_warnings catenae_no_exceptions)
endforeach()

# catenae_link_case(<probe> <probe level> <against: a level, or none> <regex, or empty to link>)
function(catenae_link_case probe level against regex)
    set(_target catenae_link_${probe}_${level}_${against})
    add_executable(${_target} EXCLUDE_FROM_ALL "${CMAKE_CURRENT_SOURCE_DIR}/${probe}.cpp")
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${level}/include"
                                                  "${PROJECT_SOURCE_DIR}/include")
    target_link_libraries(${_target} PRIVATE catenae_test_warnings catenae_no_exceptions)
    if(NOT against STREQUAL "none")
        target_link_libraries(${_target} PRIVATE catenae_link_core_${against} catenae_link_handler_${against})
    endif()
    if(regex)
        set(_expect "-DEXPECT_REGEX=${regex}")
    else()
        set(_expect -DEXPECT_SUCCESS=ON)
    endif()
    add_test(NAME link.${probe}.${level}_against_${against}
             COMMAND "${CMAKE_COMMAND}" -DBUILD_DIR=${PROJECT_BINARY_DIR} -DTARGET=${_target} -DCONFIG=$<CONFIG>
                     ${_expect} -P "${PROJECT_SOURCE_DIR}/tests/support/expect_build.cmake")
    set_tests_properties(link.${probe}.${level}_against_${against} PROPERTIES
        LABELS link RESOURCE_LOCK catenae_build_tree TIMEOUT 300)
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
        target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${_level}/include"
                                                      "${PROJECT_SOURCE_DIR}/include")
        target_link_libraries(${_target} PRIVATE catenae_test_warnings catenae_no_exceptions)
        add_test(NAME link.handler_returns.${_level}_is_stopped
                 COMMAND "${CMAKE_COMMAND}" -DBUILD_DIR=${PROJECT_BINARY_DIR} -DTARGET=${_target} -DCONFIG=$<CONFIG>
                         -DPROGRAM_DIR=${CMAKE_CURRENT_BINARY_DIR}
                         -P "${PROJECT_SOURCE_DIR}/tests/support/expect_trap.cmake")
        set_tests_properties(link.handler_returns.${_level}_is_stopped PROPERTIES
            LABELS link RESOURCE_LOCK catenae_build_tree TIMEOUT 300)
    endforeach()
endif()

# No heap: at each level a probe (tests/support/no_heap_probe.cpp) is built against that level's
# core and handler, and the scan (scripts/link_gate.py --allocators) reads what the core's
# archive, the handler's object and the probe's object leave undefined. An allocator among them
# fails the test; the C library's own start-up, which the executable links, is not read. MSVC's
# objects are read by its linker's /dump, every other toolchain's by its nm. The probe's source
# stands in tests/support/ and not here: a source of this directory is a test the trace holds to
# citing a requirement, and no requirement yet states this promise.
find_package(Python3 REQUIRED COMPONENTS Interpreter)
if(MSVC)
    set(_catenae_link_reader --dumpbin)
    set(_catenae_link_tool "${CMAKE_LINKER}")
else()
    set(_catenae_link_reader --nm)
    set(_catenae_link_tool "${CMAKE_NM}")
endif()
foreach(_level IN LISTS _catenae_link_levels)
    set(_target catenae_link_no_heap_${_level})
    add_executable(${_target} EXCLUDE_FROM_ALL "${PROJECT_SOURCE_DIR}/tests/support/no_heap_probe.cpp")
    target_include_directories(${_target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/${_level}/include"
                                                  "${PROJECT_SOURCE_DIR}/include")
    target_link_libraries(${_target} PRIVATE catenae_test_warnings catenae_no_exceptions
                                             catenae_link_core_${_level} catenae_link_handler_${_level})
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/no_heap_${_level}_$<CONFIG>.txt"
         CONTENT "$<TARGET_FILE:catenae_link_core_${_level}>\n$<JOIN:$<TARGET_OBJECTS:catenae_link_handler_${_level}>,\n>\n$<JOIN:$<TARGET_OBJECTS:${_target}>,\n>\n")
    add_test(NAME link.no_heap.${_level}
             COMMAND "${CMAKE_COMMAND}" -DBUILD_DIR=${PROJECT_BINARY_DIR} -DTARGET=${_target} -DCONFIG=$<CONFIG>
                     "-DLIST=${CMAKE_CURRENT_BINARY_DIR}/no_heap_${_level}_$<CONFIG>.txt"
                     -DPYTHON=${Python3_EXECUTABLE} -DSCRIPT=${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     -DREADER=${_catenae_link_reader} "-DTOOL=${_catenae_link_tool}"
                     -P "${PROJECT_SOURCE_DIR}/tests/support/expect_no_heap.cmake")
    set_tests_properties(link.no_heap.${_level} PROPERTIES LABELS link RESOURCE_LOCK catenae_build_tree TIMEOUT 300)
endforeach()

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
