# Copyright 2026 Timothy Place and the catenae contributors
#
# The integer log domain's polynomials are generated (tools/tablegen/log_domain_tables.cpp) and
# committed. This runs the generator and fails when the committed header is not what it writes
# now, so the coefficients cannot drift from their derivation.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=include/catenae/detail/log_domain_tables.h -DWORK=dir
#         -P check_log_domain.cmake
execute_process(COMMAND "${GENERATOR}" "${WORK}/log_domain_tables.h" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/log_domain_tables.h" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_log_domain include/catenae/detail/log_domain_tables.h")
endif()
message(STATUS "the log domain's polynomials are what the generator writes")
