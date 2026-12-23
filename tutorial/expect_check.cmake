# Copyright 2026 Timothy Place
#
# Runs a program that breaks one of catenae's rules and passes when it stopped, not at its end,
# having printed the check's code as Getting started's handler does:
#
#   cmake -DPROGRAM=<file> -DCODE=<number> [-DEMULATOR=<command;...>] -P expect_check.cmake
execute_process(COMMAND ${EMULATOR} "${PROGRAM}"
                RESULT_VARIABLE result OUTPUT_VARIABLE printed ERROR_VARIABLE printed_too)
string(APPEND printed "${printed_too}")
if(result STREQUAL "0")
    message(FATAL_ERROR "the program ran to its end:\n${printed}")
endif()
if(NOT printed MATCHES "catenae: check ${CODE} failed")
    message(FATAL_ERROR "the handler did not name check ${CODE} (the program ended with ${result}):\n${printed}")
endif()
message(STATUS "stopped at check ${CODE}, as it should")
