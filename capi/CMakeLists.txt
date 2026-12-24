# Copyright 2026 Timothy Place
#
# The C ABI (PLAN.md section 7.5, D45): catenae_manifest.h expanded into the C header and, a
# notebook's section a file, into the definitions here. They compile on every leg that builds
# them, so every target's sizes are checked against the manifest's capacities. On a host they are
# also the one shared target, catenae_c, that the battery and the notebooks load: it exports the
# manifest's functions and nothing else, which capi.TheSharedTargetExportsTheManifest pins.
enable_language(C)

file(GLOB _catenae_c_sources CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp")
add_library(catenae_c_objects OBJECT ${_catenae_c_sources})
target_include_directories(catenae_c_objects PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}"
                           PRIVATE "${PROJECT_SOURCE_DIR}/examples")
# The numbers are the battery's: contraction off, as the compiled core and the battery are.
target_link_libraries(catenae_c_objects PUBLIC catenae::catenae PRIVATE catenae_test_warnings catenae_contraction)
target_compile_definitions(catenae_c_objects PRIVATE CATENAE_C_BUILDING_SHARED)
set_target_properties(catenae_c_objects PROPERTIES POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden
                                                   VISIBILITY_INLINES_HIDDEN ON)
if(NOT MSVC)
    target_compile_options(catenae_c_objects PRIVATE -ffunction-sections -fdata-sections)
endif()

if(NOT CMAKE_CROSSCOMPILING)
    add_library(catenae_c SHARED)
    target_link_libraries(catenae_c PRIVATE catenae_c_objects catenae::catenae catenae::trap_handler)
    set_target_properties(catenae_c PROPERTIES POSITION_INDEPENDENT_CODE ON)
    # Only the manifest's functions leave the library, whatever the static core it links holds.
    if(APPLE)
        target_link_options(catenae_c PRIVATE "LINKER:-exported_symbol,_catenae_c_*")
    elseif(NOT WIN32)
        target_link_options(catenae_c PRIVATE "LINKER:--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
        set_property(TARGET catenae_c APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports.map")
    endif()
endif()

# The C ABI's battery, on a host: its own tests against the shared target, a C11 consumer, and
# the symbol pin on Linux, where `nm -D` reads the dynamic symbols.
if(NOT CMAKE_CROSSCOMPILING AND CATENAE_BUILD_TESTS)
    include(GoogleTest) # gtest_discover_tests' script is a variable of the directory that includes it
    catenae_add_test_image(catenae_capi_tests SOURCES "${PROJECT_SOURCE_DIR}/tests/capi/test_capi.cpp" OWN_HANDLER
                           LABELS capi)
    target_include_directories(catenae_capi_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
                                                          "${PROJECT_SOURCE_DIR}/examples")
    # The battery runs a chain itself beside the shared target, so it links a handler of its own.
    target_link_libraries(catenae_capi_tests PRIVATE catenae_c catenae::trap_handler)
    target_compile_definitions(catenae_capi_tests PRIVATE CATENAE_C_USING_SHARED
                               "CATENAE_C_EXPORTS_FILE=\"${CMAKE_CURRENT_SOURCE_DIR}/exports.txt\"")
    add_executable(catenae_capi_consumer "${PROJECT_SOURCE_DIR}/tests/capi/consumer.c")
    set_target_properties(catenae_capi_consumer PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_include_directories(catenae_capi_consumer PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_compile_definitions(catenae_capi_consumer PRIVATE CATENAE_C_USING_SHARED)
    target_link_libraries(catenae_capi_consumer PRIVATE catenae_c)
    if(MSVC)
        target_compile_options(catenae_capi_consumer PRIVATE /W4 /WX)
    else()
        target_compile_options(catenae_capi_consumer PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_test(NAME capi.AC11ConsumerRunsAnEntry COMMAND catenae_capi_consumer)
    set_tests_properties(capi.AC11ConsumerRunsAnEntry PROPERTIES PASS_REGULAR_EXPRESSION "CATENAE_C_CONSUMER ok=1"
                                                                 LABELS capi)
    if(WIN32)
        # The tests find the DLL beside them: discovery runs them at build time.
        foreach(_t catenae_capi_tests catenae_capi_consumer)
            add_custom_command(TARGET ${_t} PRE_LINK COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                               "$<TARGET_FILE:catenae_c>" "$<TARGET_FILE_DIR:${_t}>")
        endforeach()
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND CMAKE_NM)
        add_test(NAME capi.TheSharedTargetExportsTheManifest
                 COMMAND "${CMAKE_COMMAND}" "-DNM=${CMAKE_NM}" "-DLIBRARY=$<TARGET_FILE:catenae_c>"
                         "-DEXPORTS=${CMAKE_CURRENT_SOURCE_DIR}/exports.txt" -P
                         "${PROJECT_SOURCE_DIR}/tests/capi/exports_check.cmake")
        set_tests_properties(capi.TheSharedTargetExportsTheManifest PROPERTIES LABELS capi)
    endif()
    # The notebooks' bridge over the shared target, where it plays a chain from a MIDI queue: what it
    # refuses before the C call, a packet's words and frame as the handler is handed them, and what
    # a handler raises. It is registered where the Python that configures the build imports numpy
    # and the target is not built with a sanitizer, whose runtime a Python does not load first.
    # That is a developer's machine: no CI leg installs numpy for the Python that configures a
    # build with tests, so CI runs the script itself in ci.yml's notebooks job, in the notebooks'
    # environment, on every run that executes the notebooks.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_FOUND AND NOT CMAKE_CXX_FLAGS MATCHES "-fsanitize" AND NOT CATENAE_REALTIME_SANITIZER)
        execute_process(COMMAND ${Python3_EXECUTABLE} -c "import numpy" RESULT_VARIABLE _capi_numpy
                        OUTPUT_QUIET ERROR_QUIET)
        if(_capi_numpy EQUAL 0)
            add_test(NAME capi.TheBridgePlaysAChainFromAMidiQueue
                     COMMAND ${Python3_EXECUTABLE} "${PROJECT_SOURCE_DIR}/tests/capi/bridge.py"
                             "${PROJECT_SOURCE_DIR}" $<TARGET_FILE:catenae_c>)
            set_tests_properties(capi.TheBridgePlaysAChainFromAMidiQueue
                                 PROPERTIES PASS_REGULAR_EXPRESSION "CATENAE_PY ok=1" LABELS capi)
        endif()
    endif()
endif()
