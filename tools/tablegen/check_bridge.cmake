# Copyright 2026 Timothy Place and the catenae contributors
#
# bridge's designs are generated (tools/tablegen/bridge_tables.cpp) and committed. This runs the
# generator and fails when the committed header is not what it writes now, so bridge's rows cannot
# drift from SampleRateTap's design.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=include/catenae/bridge_tables.h -DWORK=dir -P check_bridge.cmake
execute_process(COMMAND "${GENERATOR}" "${WORK}/bridge_tables.h" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/bridge_tables.h" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_bridge include/catenae/bridge_tables.h")
endif()
message(STATUS "bridge's designs are what the generator writes")
