# Copyright 2026 Timothy Place
#
# The trial (PLAN.md section 10, CG): TapTools' delay as a throwaway catenae stage, built only
# with CATENAE_BUILD_TRIAL. It is not library code: nothing under include/ or src/ includes it.
# trial/README.md says what it shows, and what the kernels that went with D58 and D62 showed.
#
# The battery (trial/*/test_*.cpp) needs nothing but catenae. The comparison with TapTools' own
# kernel is built where CATENAE_TRIAL_TAPTOOLS names a TapTools checkout (and, where its DspTap
# submodule is not initialised, CATENAE_TRIAL_DSPTAP a DspTap one): at C++20, which TapTools
# needs.
include(GoogleTest)
file(GLOB _catenae_trial_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*/test_*.cpp)
if(NOT _catenae_trial_tests)
    message(FATAL_ERROR "trial/: no test_*.cpp under any directory")
endif()
if(CATENAE_BARE_METAL)
    add_compile_definitions(GTEST_HAS_POSIX_RE=0 GTEST_HAS_STREAM_REDIRECTION=0 GTEST_HAS_FILE_SYSTEM=0)
endif()

catenae_add_gtest_executable(catenae_trial_tests
    SOURCES ${_catenae_trial_tests} ${PROJECT_SOURCE_DIR}/tests/support/catenae_test/check_trap.cpp LABELS trial)
# The trial's headers are included as "trial/taptools/...": TapTools' own are <taptools/...>.
target_include_directories(catenae_trial_tests PRIVATE ${PROJECT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/tests/support
                                                        ${PROJECT_SOURCE_DIR}/tests/fixtures)

set(CATENAE_TRIAL_TAPTOOLS "" CACHE PATH "A TapTools checkout to compare the trial's stages with (trial/README.md)")
set(CATENAE_TRIAL_DSPTAP "" CACHE PATH "A DspTap checkout, where TapTools' submodule is not initialised")
if(CATENAE_TRIAL_TAPTOOLS AND NOT CMAKE_CROSSCOMPILING)
    if(NOT EXISTS "${CATENAE_TRIAL_TAPTOOLS}/include/taptools/delay.h")
        message(FATAL_ERROR "CATENAE_TRIAL_TAPTOOLS: no include/taptools/delay.h under ${CATENAE_TRIAL_TAPTOOLS}")
    endif()
    set(_catenae_trial_dsptap "${CATENAE_TRIAL_TAPTOOLS}/submodules/dsptap")
    if(CATENAE_TRIAL_DSPTAP)
        set(_catenae_trial_dsptap "${CATENAE_TRIAL_DSPTAP}")
    endif()
    add_executable(catenae_trial_compare taptools/compare_with_taptools.cpp)
    target_link_libraries(catenae_trial_compare PRIVATE catenae::catenae catenae::trap_handler catenae_contraction)
    target_include_directories(catenae_trial_compare PRIVATE ${PROJECT_SOURCE_DIR})
    target_include_directories(catenae_trial_compare SYSTEM PRIVATE "${CATENAE_TRIAL_TAPTOOLS}/include"
                                                                    "${_catenae_trial_dsptap}/include")
    set_target_properties(catenae_trial_compare PROPERTIES CXX_STANDARD 20 CXX_STANDARD_REQUIRED ON)
    add_test(NAME trial.TheStagesAreTapToolsKernels COMMAND catenae_trial_compare)
    set_tests_properties(trial.TheStagesAreTapToolsKernels PROPERTIES
        LABELS trial PASS_REGULAR_EXPRESSION "CATENAE_TRIAL_COMPARE scenarios_failing=0" TIMEOUT 300)
endif()
