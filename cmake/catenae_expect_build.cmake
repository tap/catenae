# Copyright 2026 Timothy Place
#
# Builds one target of a build tree and judges the result: the compile-fail cases and the link
# cases of cmake/catenae_testing.cmake run through it from CTest, catenae's own and a consumer's.
#
#   cmake -DBUILD_DIR=<tree> -DTARGET=<target> [-DCONFIG=<config>]
#         (-DEXPECT_SUCCESS=ON | -DEXPECT_REGEX=<regex> | -DEXPECT_FILE=<source>) -P catenae_expect_build.cmake
#
# EXPECT_SUCCESS: the target must build. Otherwise it must fail, and its output must match
# EXPECT_REGEX, or the regex on the "// Expect: " line of EXPECT_FILE: a failure for any other
# reason is a failure of the test, with the output printed. A "// Never: " line of EXPECT_FILE is
# a regex the output must not match: what a case that is refused in one message alone says of
# another. A file has one of each at most.
foreach(_required BUILD_DIR TARGET)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "catenae_expect_build.cmake: ${_required} is required")
    endif()
endforeach()
set(_nevers 0)
if(DEFINED EXPECT_FILE)
    file(STRINGS "${EXPECT_FILE}" _expect REGEX "^// Expect: ")
    list(LENGTH _expect _count)
    if(NOT _count EQUAL 1)
        message(FATAL_ERROR "${EXPECT_FILE} has ${_count} '// Expect: ' lines, not one")
    endif()
    string(REGEX REPLACE "^// Expect: " "" EXPECT_REGEX "${_expect}")
    file(STRINGS "${EXPECT_FILE}" _never REGEX "^// Never:")
    list(LENGTH _never _nevers)
    if(_nevers GREATER 1)
        message(FATAL_ERROR "${EXPECT_FILE} has ${_nevers} '// Never: ' lines, not one")
    endif()
    string(REGEX REPLACE "^// Never: *" "" _never "${_never}")
endif()
set(_config)
if(CONFIG)
    set(_config --config "${CONFIG}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${BUILD_DIR}" --target "${TARGET}" ${_config}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
if(EXPECT_SUCCESS)
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "${TARGET} must build, and did not:\n${_out}")
    endif()
    message(STATUS "${TARGET} built, as it must")
    return()
endif()
if(_rc EQUAL 0)
    message(FATAL_ERROR "${TARGET} built, and must not")
endif()
if(NOT _out MATCHES "${EXPECT_REGEX}")
    message(FATAL_ERROR "${TARGET} failed, but without '${EXPECT_REGEX}':\n${_out}")
endif()
set(_matched "${CMAKE_MATCH_0}")
if(_nevers EQUAL 1 AND _out MATCHES "${_never}")
    message(FATAL_ERROR "${TARGET} failed, but with '${_never}' too:\n${_out}")
endif()
message(STATUS "${TARGET} failed as it must: ${_matched}")
