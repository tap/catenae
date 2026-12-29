# Copyright 2026 Timothy Place
#
# The three-band crossover's table is generated (tools/tablegen/band_tables.cpp) and committed.
# This runs the generator and fails when the committed file is not what it writes now, so the
# table cannot drift from the designer. The whole file is compared on every host that runs this:
# the generator's words use no C library maths, and its numbers are of those words.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=examples/three_bands_tables.h -DWORK=dir -P check_bands.cmake
execute_process(COMMAND "${GENERATOR}" "${WORK}/three_bands_tables.h" RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${WORK}/three_bands_tables.h" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_bands examples/three_bands_tables.h")
endif()
message(STATUS "the three-band crossover's table is what the generator writes")
