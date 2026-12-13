# Copyright 2026 Timothy Place
#
# The residual suppressor's windows are MuTap's symmetric Hann in glibc's cos and cosf, generated
# (tools/tablegen/suppressor_windows.cpp) and committed. This runs the generator and fails when the
# committed file is not what it writes now; it is run on x86-64 Linux alone, where the values are
# glibc's as MuTap's fingerprint lines recorded them.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=src/suppressor_windows.cpp -DWORK=dir
#         -P check_suppressor_windows.cmake
execute_process(COMMAND "${GENERATOR}" "${WORK}/suppressor_windows.cpp" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/suppressor_windows.cpp" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_suppressor_windows src/suppressor_windows.cpp")
endif()
message(STATUS "the suppressor's windows are what the generator writes")
