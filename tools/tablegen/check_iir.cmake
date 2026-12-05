# Copyright 2026 Timothy Place
#
# The recursive designs are generated (tools/tablegen/iir_tables.cpp) and committed. This runs the
# generator and fails when the committed header is not what it writes now, so the half-bands, the
# third-bands and the guard band filter's designs cannot drift from their derivation or from the
# rows carried.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=include/catenae/iir_tables.h -DWORK=dir -P check_iir.cmake
#
# The header's delays and deviations are the last bits of the C library's maths on the host that
# wrote it, x86-64 Linux, so the whole header is compared there alone. With -DDESIGNER_ONLY=ON the
# comparison is of the nonlinear third-bands' section less its two deviations: what the designer
# of tools/tablegen/iir_thirdband_design.h finds, which uses no C library maths and is to be the
# same bits on every host. That form is the check on a host of another processor.
execute_process(COMMAND "${GENERATOR}" "${WORK}/iir_tables.h" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
if(DESIGNER_ONLY)
    # The nonlinear third-bands' section of a header, less its deviations.
    function(designers_section path out)
        file(READ "${path}" text)
        string(REPLACE "\r\n" "\n" text "${text}")
        string(FIND "${text}" "// ---- The nonlinear three-path third-bands: the generator's own designer ----" first)
        string(FIND "${text}" "// ---- The near-linear three-path third-bands: catenae's committed designs ----" last)
        if(first LESS 0 OR last LESS first)
            message(FATAL_ERROR "${path} has no section of nonlinear third-bands")
        endif()
        math(EXPR length "${last} - ${first}")
        string(SUBSTRING "${text}" ${first} ${length} section)
        string(REGEX REPLACE "[^\n]*double deviation_(down|up) = [^\n]*\n" "" section "${section}")
        string(FIND "${section}" "coefficients = {{" designs)
        if(designs LESS 0)
            message(FATAL_ERROR "${path}'s section of nonlinear third-bands holds no design")
        endif()
        set(${out} "${section}" PARENT_SCOPE)
    endfunction()
    designers_section("${WORK}/iir_tables.h" written)
    designers_section("${COMMITTED}" committed)
    string(COMPARE EQUAL "${written}" "${committed}" same)
    if(NOT same)
        message(FATAL_ERROR "the nonlinear third-bands in ${COMMITTED} are not what the designer finds on this host")
    endif()
    message(STATUS "the nonlinear third-bands are what the designer finds on this host")
    return()
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/iir_tables.h" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_iir include/catenae/iir_tables.h")
endif()
message(STATUS "the recursive designs are what the generator writes")
