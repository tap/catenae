# Copyright 2026 Timothy Place
# Build only the Catenae consumers. The GRIN project runs its own library tests.
if(CATENAE_GRIN_SOURCE_DIR)
    if(NOT EXISTS "${CATENAE_GRIN_SOURCE_DIR}/include/grin/osc.h"
       OR NOT EXISTS "${CATENAE_GRIN_SOURCE_DIR}/src/osc.cpp")
        message(FATAL_ERROR "CATENAE_GRIN_SOURCE_DIR must point to a GRIN source tree")
    endif()
    set(GRIN_BUILD_TESTS OFF)
    set(GRIN_BUILD_TUTORIAL OFF)
    set(GRIN_BUILD_C_API OFF)
    if(CATENAE_CHECKS STREQUAL "audit")
        set(GRIN_AUDIT ON)
    else()
        set(GRIN_AUDIT OFF)
    endif()
    add_subdirectory("${CATENAE_GRIN_SOURCE_DIR}" "${CMAKE_CURRENT_BINARY_DIR}/external" EXCLUDE_FROM_ALL)
else()
    # Override any cached result so a different prefix cannot silently reuse an old package.
    set(grin_DIR "${CATENAE_GRIN_INSTALL_DIR}/lib/cmake/grin")
    find_package(grin CONFIG REQUIRED PATHS "${grin_DIR}" NO_DEFAULT_PATH)
endif()

find_package(Threads REQUIRED)
add_executable(grin_clock_test tests/catenae.cpp)
add_executable(grin_playback tests/playback.cpp)
foreach(target grin_clock_test grin_playback)
    target_link_libraries(${target} PRIVATE grin::grin catenae catenae_trap_handler
                          catenae_test_warnings catenae_no_exceptions)
endforeach()
target_link_libraries(grin_playback PRIVATE Threads::Threads)
add_test(NAME grin_clock COMMAND grin_clock_test)
add_test(NAME grin_playback COMMAND grin_playback)
set_tests_properties(grin_playback PROPERTIES TIMEOUT 60)
add_subdirectory(integration)
