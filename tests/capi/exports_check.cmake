# Copyright 2026 Timothy Place and the catenae contributors
#
# capi.TheSharedTargetExportsTheManifest: the shared target's defined dynamic symbols are exactly
# capi/exports.txt, which capi.TheExportListIsTheManifests holds to the manifest's rows.
#
#   cmake -DNM=<nm> -DLIBRARY=<libcatenae_c.so> -DEXPORTS=<capi/exports.txt> -P exports_check.cmake
execute_process(COMMAND "${NM}" -D --defined-only "${LIBRARY}" OUTPUT_VARIABLE _symbols RESULT_VARIABLE _rc)
if(NOT _rc EQUAL 0)
    message(FATAL_ERROR "${NM} -D --defined-only ${LIBRARY} failed: ${_rc}")
endif()
string(REPLACE "\n" ";" _lines "${_symbols}")
set(_exported "")
foreach(_line IN LISTS _lines)
    # "<address> <type> <name>": every defined symbol, of any type, is an export.
    if(_line MATCHES "^[0-9a-fA-F]+ [A-Za-z] ([^ ]+)$")
        list(APPEND _exported "${CMAKE_MATCH_1}")
    endif()
endforeach()
list(SORT _exported)

file(STRINGS "${EXPORTS}" _listed REGEX "^[^#]")
list(SORT _listed)

set(_extra ${_exported})
list(REMOVE_ITEM _extra ${_listed})
set(_missing ${_listed})
list(REMOVE_ITEM _missing ${_exported})
list(LENGTH _exported _n)
if(_extra OR _missing)
    message(FATAL_ERROR "the shared target's exports are not capi/exports.txt\n  exported, not listed: ${_extra}\n"
                        "  listed, not exported: ${_missing}")
endif()
message(STATUS "the shared target exports the ${_n} functions capi/exports.txt lists, and nothing else")
