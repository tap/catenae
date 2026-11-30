# Copyright 2026 Timothy Place and the catenae contributors
#
# The recursive designs are generated (tools/tablegen/iir_tables.cpp) and committed. This runs the
# generator and fails when the committed header is not what it writes now, so the half-bands and
# the guard band filter's designs cannot drift from their derivation or from the rows carried.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=include/catenae/iir_tables.h -DWORK=dir -P check_iir.cmake
execute_process(COMMAND "${GENERATOR}" "${WORK}/iir_tables.h" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/iir_tables.h" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_iir include/catenae/iir_tables.h")
endif()
message(STATUS "the recursive designs are what the generator writes")
