# Copyright 2026 Timothy Place and the catenae contributors
#
# The asynchronous converter's four ROM banks are generated (tools/tablegen/async_bank_tables.cpp)
# and committed as sources of the core. This runs the generator and fails when a committed file
# is not what it writes now, so the banks cannot drift from the designer.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=src -DWORK=dir -P check_async_banks.cmake
file(MAKE_DIRECTORY "${WORK}/async_banks")
execute_process(COMMAND "${GENERATOR}" "${WORK}/async_banks" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
foreach(bank fast balanced program transparent)
    execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/async_banks/async_bank_${bank}.cpp"
                            "${COMMITTED}/async_bank_${bank}.cpp" RESULT_VARIABLE differs)
    if(NOT differs EQUAL 0)
        message(FATAL_ERROR "${COMMITTED}/async_bank_${bank}.cpp is not what the generator writes now; regenerate it:\n"
                            "  catenae_tablegen_async_banks src")
    endif()
endforeach()
message(STATUS "the asynchronous converter's banks are what the generator writes")
