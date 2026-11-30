# Copyright 2026 Timothy Place and the catenae contributors
#
# The fit milestone (PLAN.md section 10, CF): throwaway skeletons of SampleRateTap's three
# engines written against C0b's and C1's contracts, built only with CATENAE_BUILD_FIT. They
# are not library code: nothing under include/ or src/ includes them, and they are deleted
# when C7 and C8 bring the engines themselves. fit/README.md says what each one shows.
#
# Each engine's directory holds its headers and its tests (test_*.cpp); the glob takes them
# all, so a skeleton adds files without editing this one.
# GoogleTest's discovery reads a variable its module sets in the including directory's scope.
include(GoogleTest)
file(GLOB _catenae_fit_tests CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*/test_*.cpp)
if(NOT _catenae_fit_tests)
    message(FATAL_ERROR "fit/: no test_*.cpp under any skeleton's directory")
endif()
# GoogleTest's feature macros as tests/CMakeLists.txt sets them for bare metal: they are
# directory-scoped there, so this directory sets them for its own target.
if(CATENAE_BARE_METAL)
    add_compile_definitions(GTEST_HAS_POSIX_RE=0 GTEST_HAS_STREAM_REDIRECTION=0 GTEST_HAS_FILE_SYSTEM=0)
endif()

# The battery's check handler and generic harness, and its fixture stages, as the battery has
# them (tests/CMakeLists.txt).
catenae_add_gtest_executable(catenae_fit_tests
    SOURCES ${_catenae_fit_tests} ${PROJECT_SOURCE_DIR}/tests/support/catenae_test/check_trap.cpp LABELS fit)
target_include_directories(catenae_fit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/tests/support
                                                      ${PROJECT_SOURCE_DIR}/tests/fixtures)

# The first C ABI manifest (PLAN.md section 7.5): capi/catenae_manifest.h expanded into the C
# header and the C++ definitions. The tests compile the definitions in, and a C11 consumer
# beside them; hosted builds also build CF's shared target, catenae_fit_c since C6 gave the name
# catenae_c to the shipped one (capi/).
enable_language(C)
target_sources(catenae_fit_tests PRIVATE capi/catenae_c.cpp capi/c_consumer.c)
target_include_directories(catenae_fit_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/capi ${PROJECT_SOURCE_DIR}/examples)
set_source_files_properties(capi/c_consumer.c PROPERTIES COMPILE_OPTIONS "-std=c11;-Wall;-Wextra;-Wpedantic;-Werror")
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Generic")
    add_library(catenae_fit_c SHARED capi/catenae_c.cpp)
    target_include_directories(catenae_fit_c PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/capi
                                                 ${PROJECT_SOURCE_DIR}/examples)
    target_link_libraries(catenae_fit_c PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings
                                            catenae_contraction)
    set_target_properties(catenae_fit_c PROPERTIES CXX_VISIBILITY_PRESET default POSITION_INDEPENDENT_CODE ON)
endif()
