# Copyright 2026 Timothy Place
#
# The three-band crossover's table and the third-octave bank's are generated
# (tools/tablegen/band_tables.cpp) and committed. This runs the generator and fails when the
# committed file it is given is not what it writes now, so a table cannot drift from its designer.
# The whole file is compared on every host that runs this: the generator writes nothing that a C
# library's last bits decide.
#
#   cmake -DGENERATOR=exe -DCOMMITTED=examples/NAME -DWORK=dir -P check_bands.cmake
#
# where NAME is three_bands_tables.h or third_octaves_tables.h. The two checks may run at once, so
# each writes to a directory of its own.
get_filename_component(name "${COMMITTED}" NAME)
set(written "${WORK}/tablegen_${name}.d")
file(MAKE_DIRECTORY "${written}")
execute_process(COMMAND "${GENERATOR}" "${written}/three_bands_tables.h" "${written}/third_octaves_tables.h"
                RESULT_VARIABLE ran)
if(NOT ran EQUAL 0)
    message(FATAL_ERROR "the generator failed (${ran})")
endif()
execute_process(COMMAND "${CMAKE_COMMAND}" -E compare_files --ignore-eol "${written}/${name}" "${COMMITTED}"
                RESULT_VARIABLE differs)
if(NOT differs EQUAL 0)
    message(FATAL_ERROR "${COMMITTED} is not what the generator writes now; regenerate it:\n"
                        "  catenae_tablegen_bands examples/three_bands_tables.h examples/third_octaves_tables.h")
endif()
message(STATUS "${name} is what the generator writes")
