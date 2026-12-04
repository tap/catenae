# Copyright 2026 Timothy Place
#
# Runs a program that must reach its check handler and then be stopped by a trap, not run on
# (tests/link/handler_returns.cpp, CAT-CHECK-006).
#
#   cmake -DBUILD_DIR=<tree> -DTARGET=<target> -DPROGRAM_DIR=<its directory> [-DCONFIG=<config>]
#         -P expect_trap.cmake
#
# The target is built first, then found in its directory, or in that directory's <config> where
# the generator has several. The program must print CATENAE_HANDLER_REACHED, must not print
# CATENAE_RAN_ON, and must not exit with 0: a trap ends it by a signal, or on Windows by a
# fail-fast exit code.
foreach(_required BUILD_DIR TARGET PROGRAM_DIR)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "expect_trap.cmake: ${_required} is required")
    endif()
endforeach()
set(_config)
if(CONFIG)
    set(_config --config "${CONFIG}")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" --build "${BUILD_DIR}" --target "${TARGET}" ${_config}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "${TARGET} must build, and did not:\n${_out}")
endif()
find_program(_program NAMES "${TARGET}" PATHS "${PROGRAM_DIR}/${CONFIG}" "${PROGRAM_DIR}" NO_DEFAULT_PATH NO_CACHE)
if(NOT _program)
    message(FATAL_ERROR "${TARGET} was built, and is not in ${PROGRAM_DIR} or its ${CONFIG}")
endif()
execute_process(COMMAND "${_program}" RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _err)
if(NOT _out MATCHES "CATENAE_HANDLER_REACHED")
    message(FATAL_ERROR "${TARGET} did not reach its handler (${_rc}):\n${_out}\n${_err}")
endif()
if(_out MATCHES "CATENAE_RAN_ON")
    message(FATAL_ERROR "${TARGET} ran on after its handler returned:\n${_out}")
endif()
if("${_rc}" STREQUAL "0")
    message(FATAL_ERROR "${TARGET} exited with 0 after its handler returned")
endif()
message(STATUS "${TARGET} was stopped behind its handler: ${_rc}")
