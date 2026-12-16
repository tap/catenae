# Copyright 2026 Timothy Place
#
# Builds a link-test probe and scans what it links for an allocator
# (tests/support/no_heap_probe.cpp, tests/link/CMakeLists.txt).
#
#   cmake -DBUILD_DIR=<tree> -DTARGET=<target> -DLIST=<file> -DPYTHON=<python> -DSCRIPT=<link_gate.py>
#         -DREADER=<--nm or --dumpbin> -DTOOL=<nm, or MSVC's linker> [-DCONFIG=<config>]
#         -P expect_no_heap.cmake
#
# The target is built first, with the core's archive and the handler's objects it links. LIST
# names them, a path to a line, written by file(GENERATE) when the tree was generated: the test's
# command names no target's file, which CTest 4.5 takes for a file that must exist before the
# test starts. The scan reads each file's undefined symbols and fails on an allocator.
foreach(_required BUILD_DIR TARGET LIST PYTHON SCRIPT READER TOOL)
    if(NOT DEFINED ${_required})
        message(FATAL_ERROR "expect_no_heap.cmake: ${_required} is required")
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
file(STRINGS "${LIST}" _files)
if(NOT _files)
    message(FATAL_ERROR "${LIST} names no file")
endif()
execute_process(COMMAND "${PYTHON}" "${SCRIPT}" --allocators "${READER}" "${TOOL}" ${_files}
                RESULT_VARIABLE _rc OUTPUT_VARIABLE _out ERROR_VARIABLE _out)
message("${_out}")
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "${TARGET}: the scan refused what it links")
endif()
