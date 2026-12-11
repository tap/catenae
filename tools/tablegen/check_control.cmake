# Copyright 2026 Timothy Place
#
# The controls' tables are committed rows (tools/tablegen/control_rows.h, which
# tools/reference/make_control_tables.py writes) carried into the library's header by
# tools/tablegen/control_tables.cpp. This runs the generator and fails when the committed header is
# not what it writes now, so the header cannot drift from the rows.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=include/catenae/detail/control_tables.h -DWORK=dir
#         -P check_control.cmake
execute_process(COMMAND "${GENERATOR}" "${WORK}/control_tables.h" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/control_tables.h" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_control include/catenae/detail/control_tables.h")
endif()
message(STATUS "the controls' tables are what the generator writes")
