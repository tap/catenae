# Copyright 2026 Timothy Place
#
# catenae's reference build (D26, PLAN.md section 7.4). `add_subdirectory` gives one target,
# catenae::catenae: the headers of include/ and the compiled core of src/, built from source
# with the consumer's target flags. The wscript is the waf build of the same files.
cmake_minimum_required(VERSION 3.25)

# The version, in one place per build: here and in the wscript's VERSION, both kept equal to
# include/catenae/version.h by the battery (CAT-VERSION-001).
project(catenae VERSION 0.0.0 LANGUAGES CXX)

# Warnings are errors where catenae is the project being built and off where it is consumed
# (PLAN.md section 7.3).
option(CATENAE_WERROR "Treat warnings as errors in catenae's own targets" ${PROJECT_IS_TOP_LEVEL})
option(CATENAE_BUILD_TESTS "Build catenae's battery" ${PROJECT_IS_TOP_LEVEL})
option(CATENAE_BUILD_EXAMPLES "Build the examples the guide includes" ${PROJECT_IS_TOP_LEVEL})
option(CATENAE_BUILD_BENCH "Build the ratchet's workloads, the size probes and the link-gate fixtures" OFF)
option(CATENAE_COVERAGE "Instrument every target for Clang's source-based coverage" OFF)
option(CATENAE_REALTIME_SANITIZER "Build with Clang's realtime sanitizer, the battery's audio-path calls checked" OFF)
option(CATENAE_AMALGAMATION "Build the compiled core from the amalgamated catenae.cpp (scripts/amalgamate.py)" OFF)
# The test support (cmake/catenae_testing.cmake): what the battery is built with, offered to a
# project that builds catenae, public and provisional. The battery needs it.
option(CATENAE_TEST_SUPPORT "Offer catenae's test support: catenae::test_support and the functions that make test images and cases"
       ${CATENAE_BUILD_TESTS})

# The standard of catenae's own build: 17, 20 or 23 (D2: the same files at each). A consumer's
# own setting wins; the library itself asks for C++17 and nothing later.
set(CATENAE_CXX_STANDARD 17 CACHE STRING "C++ standard of catenae's own build: 17, 20 or 23")
set_property(CACHE CATENAE_CXX_STANDARD PROPERTY STRINGS 17 20 23)
if(PROJECT_IS_TOP_LEVEL)
    if(NOT CATENAE_CXX_STANDARD MATCHES "^(17|20|23)$")
        message(FATAL_ERROR "CATENAE_CXX_STANDARD is 17, 20 or 23 (got '${CATENAE_CXX_STANDARD}')")
    endif()
    set(CMAKE_CXX_STANDARD ${CATENAE_CXX_STANDARD})
    set(CMAKE_CXX_STANDARD_REQUIRED ON)
    set(CMAKE_CXX_EXTENSIONS OFF)
endif()

include(cmake/catenae_flags.cmake)
include(cmake/catenae_warnings.cmake)

# The check level (D27, PLAN.md section 3.4): boundary, the default, or audit, independent of the
# build type. It is written into catenae/config.h, which catenae/namespace.h spells into the
# inline namespace, so code built at one level does not link against the other.
set(CATENAE_CHECKS boundary CACHE STRING "catenae's check level: boundary or audit")
set_property(CACHE CATENAE_CHECKS PROPERTY STRINGS boundary audit)
if(NOT CATENAE_CHECKS MATCHES "^(boundary|audit)$")
    message(FATAL_ERROR "CATENAE_CHECKS is boundary or audit (got '${CATENAE_CHECKS}')")
endif()
string(TOUPPER "CATENAE_CHECKS_${CATENAE_CHECKS}" CATENAE_CHECKS_VALUE)
# The host's flush-to-zero setting (AOU-008): on, the default, or off. It is written into
# catenae/config.h; at the audit level a recursive stage checks the thread's setting against it.
set(CATENAE_FLUSH_TO_ZERO on CACHE STRING "whether the host flushes subnormals to zero: on or off")
set_property(CACHE CATENAE_FLUSH_TO_ZERO PROPERTY STRINGS on off)
if(NOT CATENAE_FLUSH_TO_ZERO MATCHES "^(on|off)$")
    message(FATAL_ERROR "CATENAE_FLUSH_TO_ZERO is on or off (got '${CATENAE_FLUSH_TO_ZERO}')")
endif()
if(CATENAE_FLUSH_TO_ZERO STREQUAL "on")
    set(CATENAE_FLUSH_TO_ZERO_VALUE 1)
else()
    set(CATENAE_FLUSH_TO_ZERO_VALUE 0)
endif()
set(CATENAE_CONFIG_WRITER "CMake")

# The FFT back end of each sample type (D28, PLAN.md section 7.2), each a choice from its own list
# and `own` by default, written into catenae/config.h and spelled into the inline namespace.
# `none` leaves that type's FFT out. vDSP is Apple's; CMSIS-DSP is the consumer's copy, a CMake
# target (CATENAE_CMSIS_DSP_TARGET) that carries its include directories and its configuration
# macros, never vendored here.
foreach(_catenae_fft IN ITEMS "F32;own|cmsis|vdsp|none" "F64;own|vdsp|none" "Q15;own|cmsis|none"
                              "Q31;own|cmsis|none")
    list(GET _catenae_fft 0 _catenae_type)
    list(GET _catenae_fft 1 _catenae_choices)
    set(CATENAE_FFT_${_catenae_type} own CACHE STRING "catenae's ${_catenae_type} FFT back end: ${_catenae_choices}")
    string(REPLACE "|" ";" _catenae_list "${_catenae_choices}")
    set_property(CACHE CATENAE_FFT_${_catenae_type} PROPERTY STRINGS ${_catenae_list})
    if(NOT CATENAE_FFT_${_catenae_type} IN_LIST _catenae_list)
        message(FATAL_ERROR "CATENAE_FFT_${_catenae_type} is one of ${_catenae_choices} "
                            "(got '${CATENAE_FFT_${_catenae_type}}')")
    endif()
    if(CATENAE_FFT_${_catenae_type} STREQUAL "vdsp")
        set(_catenae_fft_vdsp TRUE)
        if(NOT APPLE)
            message(FATAL_ERROR "CATENAE_FFT_${_catenae_type}=vdsp: vDSP is Apple's Accelerate framework")
        endif()
    elseif(CATENAE_FFT_${_catenae_type} STREQUAL "cmsis")
        set(_catenae_fft_cmsis TRUE)
    endif()
    string(TOUPPER "CATENAE_FFT_${CATENAE_FFT_${_catenae_type}}" CATENAE_FFT_${_catenae_type}_VALUE)
endforeach()

# The C ABI and its shared target (PLAN.md section 7.5): the notebooks measure the own engines, so
# by default it is built where every format's FFT is the own engine's.
if(CATENAE_FFT_F32 STREQUAL "own" AND CATENAE_FFT_F64 STREQUAL "own" AND CATENAE_FFT_Q15 STREQUAL "own"
   AND CATENAE_FFT_Q31 STREQUAL "own")
    set(_catenae_capi_default ${PROJECT_IS_TOP_LEVEL})
else()
    set(_catenae_capi_default OFF)
endif()
option(CATENAE_BUILD_CAPI "Build the C ABI from capi/catenae_manifest.h, and its shared target on a host"
       ${_catenae_capi_default})

# CMSIS-DSP: the consumer's target. Where none is defined yet and CATENAE_CMSIS_DSP_SOURCE names a
# checkout (CI fetches one pinned release, scripts/fetch_cmsis.sh), it is added here, its
# configuration from its own options (HELIUM, FASTBUILD) and CMSIS-Core from CATENAE_CMSIS_CORE.
set(CATENAE_CMSIS_DSP_TARGET CMSISDSP CACHE STRING "the CMake target of the consumer's CMSIS-DSP")
set(CATENAE_CMSIS_DSP_SOURCE "" CACHE PATH "a CMSIS-DSP checkout to add when its target is not defined")
set(CATENAE_CMSIS_CORE "" CACHE PATH "CMSIS-Core (CMSIS_6/CMSIS/Core) for CATENAE_CMSIS_DSP_SOURCE")
if(_catenae_fft_cmsis AND NOT TARGET ${CATENAE_CMSIS_DSP_TARGET})
    if(NOT CATENAE_CMSIS_DSP_SOURCE)
        message(FATAL_ERROR "an FFT back end is cmsis, and there is no target ${CATENAE_CMSIS_DSP_TARGET}: define "
                            "the consumer's CMSIS-DSP target before catenae, or set CATENAE_CMSIS_DSP_SOURCE "
                            "and CATENAE_CMSIS_CORE to a checkout of each")
    endif()
    set(CMSISCORE "${CATENAE_CMSIS_CORE}")
    add_subdirectory("${CATENAE_CMSIS_DSP_SOURCE}/Source" "${PROJECT_BINARY_DIR}/cmsis-dsp" EXCLUDE_FROM_ALL)
endif()

# The back ends a target that compiles the core uses (catenae, and the link tests' cores): CMSIS-DSP's
# headers and configuration for the adapters, and its objects at link time; Accelerate for vDSP.
# CMSIS-DSP's headers are the consumer's and arrive as system headers: the warning sets are
# catenae's, not its (PLAN.md section 7.3).
function(catenae_use_fft_backends target)
    if(_catenae_fft_cmsis)
        target_link_libraries(${target} PRIVATE "$<LINK_ONLY:${CATENAE_CMSIS_DSP_TARGET}>")
        target_include_directories(
            ${target} SYSTEM PRIVATE "$<TARGET_PROPERTY:${CATENAE_CMSIS_DSP_TARGET},INTERFACE_INCLUDE_DIRECTORIES>")
        target_compile_definitions(
            ${target} PRIVATE "$<TARGET_PROPERTY:${CATENAE_CMSIS_DSP_TARGET},INTERFACE_COMPILE_DEFINITIONS>")
    endif()
    if(_catenae_fft_vdsp)
        target_link_libraries(${target} PUBLIC "-framework Accelerate")
    endif()
endfunction()

if(CATENAE_COVERAGE)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR "CATENAE_COVERAGE needs Clang (source-based coverage)")
    endif()
    # C++ only: the C ABI's C11 consumer may be compiled by another C compiler (CC).
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fprofile-instr-generate;-fcoverage-mapping>")
    add_link_options("$<$<LINK_LANGUAGE:CXX>:-fprofile-instr-generate>")
endif()

# Clang's realtime sanitizer (Clang 20 and later): the battery makes its audio-path calls through
# catenae_test::on_audio_path, which the sanitizer stops at any allocation, lock or blocking
# system call it reaches. The warning sets turn its compile-time counterpart off in this build
# alone (cmake/catenae_warnings.cmake). The C ABI's C11 consumer links the sanitized shared
# target, so CC is a Clang 20 too.
if(CATENAE_REALTIME_SANITIZER)
    if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR CMAKE_CXX_COMPILER_VERSION VERSION_LESS 20)
        message(FATAL_ERROR "CATENAE_REALTIME_SANITIZER needs Clang 20 or later (-fsanitize=realtime)")
    endif()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fsanitize=realtime>")
    add_link_options("$<$<LINK_LANGUAGE:C,CXX>:-fsanitize=realtime>")
endif()

# The compiled core (D4). From the amalgamation it is the one generated file; otherwise every
# source of src/.
if(CATENAE_AMALGAMATION)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_catenae_amalgamation "${PROJECT_BINARY_DIR}/amalgamation")
    execute_process(
        COMMAND "${Python3_EXECUTABLE}" "${PROJECT_SOURCE_DIR}/scripts/amalgamate.py" --out "${_catenae_amalgamation}"
                --checks "${CATENAE_CHECKS}" --flush-to-zero "${CATENAE_FLUSH_TO_ZERO}" --fft-f32 "${CATENAE_FFT_F32}"
                --fft-f64 "${CATENAE_FFT_F64}" --fft-q15 "${CATENAE_FFT_Q15}" --fft-q31 "${CATENAE_FFT_Q31}"
        COMMAND_ERROR_IS_FATAL ANY)
    set(_catenae_sources "${_catenae_amalgamation}/catenae.cpp")
    set(_catenae_include "${_catenae_amalgamation}/include")
else()
    file(GLOB _catenae_sources CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/src/*.cpp")
    # catenae/config.h is the build's, written beside the headers into the build tree.
    configure_file("${PROJECT_SOURCE_DIR}/tools/config/config.h.in"
                   "${PROJECT_BINARY_DIR}/generated/include/catenae/config.h" @ONLY)
    set(_catenae_include "${PROJECT_BINARY_DIR}/generated/include" "${PROJECT_SOURCE_DIR}/include")
endif()

add_library(catenae STATIC ${_catenae_sources})
add_library(catenae::catenae ALIAS catenae)
# Never a system include: catenae's headers are held to the warning sets in every consumer's
# view (PLAN.md section 7.3).
target_include_directories(catenae PUBLIC "$<BUILD_INTERFACE:${_catenae_include}>")
target_compile_features(catenae PUBLIC cxx_std_17)
target_link_libraries(catenae PRIVATE catenae_library_warnings catenae_no_exceptions catenae_contraction
                                      catenae_constexpr)
catenae_use_fft_backends(catenae)
# One copy of the compiled code, dropped when unused (PLAN.md section 7.1).
if(NOT MSVC)
    target_compile_options(catenae PRIVATE -ffunction-sections -fdata-sections)
endif()

# The default handler, which traps (PLAN.md section 3.4): not part of the core, which defines no
# handler. An integrator links it, or defines check_failed where their system has a safe state.
add_library(catenae_trap_handler OBJECT "${PROJECT_SOURCE_DIR}/src/handler/trap.cpp")
add_library(catenae::trap_handler ALIAS catenae_trap_handler)
target_link_libraries(catenae_trap_handler PRIVATE catenae catenae_library_warnings catenae_no_exceptions)

if(PROJECT_IS_TOP_LEVEL)
    include(cmake/catenae_header_checks.cmake)
endif()

if(CATENAE_BUILD_TESTS AND NOT CATENAE_TEST_SUPPORT)
    message(FATAL_ERROR "CATENAE_BUILD_TESTS needs CATENAE_TEST_SUPPORT: the battery is built with it")
endif()
if(CATENAE_TEST_SUPPORT)
    include(cmake/catenae_testing.cmake)
endif()

if(CATENAE_BUILD_TESTS OR CATENAE_BUILD_EXAMPLES OR CATENAE_BUILD_BENCH)
    enable_testing()
endif()
if(CATENAE_BUILD_TESTS)
    add_subdirectory(tests)
    # Exercise the independent GRIN library in hosted development builds only.
    if(PROJECT_IS_TOP_LEVEL AND NOT CMAKE_CROSSCOMPILING)
        set(GRIN_BUILD_TESTS ON)
        if(CATENAE_CHECKS STREQUAL "audit")
            set(GRIN_AUDIT ON)
        else()
            set(GRIN_AUDIT OFF)
        endif()
        add_subdirectory(grin)
    elseif(PROJECT_IS_TOP_LEVEL AND CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux"
           AND CMAKE_CXX_COMPILER MATCHES "arm-none-eabi-g[+][+]"
           AND CATENAE_CHECKS STREQUAL "boundary")
        # Use the installed GNU Arm tools for link-only GRIN probes. No firmware changes.
        get_filename_component(_grin_bin "${CMAKE_CXX_COMPILER}" DIRECTORY)
        foreach(_cpu cortex-m0 cortex-m4 cortex-m33 cortex-m55)
            add_test(NAME grin_size_${_cpu}
                COMMAND ${CMAKE_COMMAND} -E env "CROSS_COMPILE=${_grin_bin}/arm-none-eabi-"
                    "CXX=${CMAKE_CXX_COMPILER}" "TARGET_FLAGS=-mcpu=${_cpu} -mthumb -mfloat-abi=soft"
                    sh "${CMAKE_CURRENT_SOURCE_DIR}/grin/bench/measure.sh")
        endforeach()
    endif()
endif()
if(CATENAE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
if(CATENAE_BUILD_BENCH)
    # The harness measures the shipping level. Most of its images link no check handler: at
    # boundary no check is left in them, and that they link is the evidence. At audit each would
    # want a handler, and would count what no baseline records.
    if(NOT CATENAE_CHECKS STREQUAL "boundary")
        message(FATAL_ERROR "CATENAE_BUILD_BENCH measures the shipping level: configure it with "
                            "CATENAE_CHECKS=boundary (bench/README.md), or leave the bench out of an audit build")
    endif()
    add_subdirectory(bench)
endif()
if(CATENAE_BUILD_CAPI)
    add_subdirectory(capi)
endif()
