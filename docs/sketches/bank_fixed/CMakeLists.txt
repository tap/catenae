# Copyright 2026 Timothy Place
#
# Throwaway (docs/sketches/bank_fixed): the workloads cost.sh counts, on catenae as a subdirectory:
# the bank and the meter in integers (cost.cpp) beside the library's own in float (bench/icount/filter_bank_main.cpp).
cmake_minimum_required(VERSION 3.25)
project(bank_fixed_cost LANGUAGES CXX)
get_filename_component(_root "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(CATENAE_CXX_STANDARD 17 CACHE STRING "C++ standard")
set(CMAKE_CXX_STANDARD ${CATENAE_CXX_STANDARD})
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
add_compile_options(-fno-exceptions -fno-rtti -Wall -Wextra)
add_subdirectory("${_root}" catenae)

function(workload name source)
    add_executable(sketch_icount_${name} ${source})
    target_compile_definitions(sketch_icount_${name} PRIVATE ${ARGN})
    target_include_directories(sketch_icount_${name} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${_root}/tools/probe")
    target_link_libraries(sketch_icount_${name} PRIVATE catenae::catenae catenae::trap_handler)
    set_target_properties(sketch_icount_${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/icount")
endfunction()

foreach(_shape IN ITEMS 10:1 10:3 31:1 31:3)
    string(REPLACE ":" ";" _parts "${_shape}")
    list(GET _parts 0 _bands)
    list(GET _parts 1 _sections)
    foreach(_kind IN ITEMS steps:0 rest:1 ramp:2 meter:3)
        string(REPLACE ":" ";" _parts "${_kind}")
        list(GET _parts 0 _name)
        list(GET _parts 1 _id)
        set(_row ${_bands}_${_sections}_${_name})
        workload(${_row}_f32 "${_root}/bench/icount/filter_bank_main.cpp" CATENAE_FILTER_BANK_KIND=${_id}
                 CATENAE_FILTER_BANK_BANDS=${_bands} CATENAE_FILTER_BANK_SECTIONS=${_sections})
        foreach(_format IN ITEMS q4_27 q31 q15)
            # q31's bank and Q4.27's differ by a shift, and the meter's kernel is one for every format.
            if(_format STREQUAL "q4_27" OR _shape STREQUAL "31:3")
                workload(${_row}_${_format} cost.cpp COST_KIND=${_id} COST_BANDS=${_bands} COST_SECTIONS=${_sections}
                         COST_S=catenae::${_format})
            endif()
        endforeach()
    endforeach()
    # The two other ways to a fixed-point chain's bands: float between converts, and bank.h's other form.
    foreach(_kind IN ITEMS convert_steps:4 convert_meter:5 direct_steps:6 direct_meter:7)
        string(REPLACE ":" ";" _parts "${_kind}")
        list(GET _parts 0 _name)
        list(GET _parts 1 _id)
        workload(${_bands}_${_sections}_${_name}_q4_27 cost.cpp COST_KIND=${_id} COST_BANDS=${_bands}
                 COST_SECTIONS=${_sections} COST_S=catenae::q4_27)
    endforeach()
endforeach()
workload(31_3_convert_steps_q31 cost.cpp COST_KIND=4 COST_BANDS=31 COST_SECTIONS=3 COST_S=catenae::q31)
workload(31_3_convert_steps_q15 cost.cpp COST_KIND=4 COST_BANDS=31 COST_SECTIONS=3 COST_S=catenae::q15)
workload(31_3_convert_meter_q31 cost.cpp COST_KIND=5 COST_BANDS=31 COST_SECTIONS=3 COST_S=catenae::q31)
workload(31_3_convert_meter_q15 cost.cpp COST_KIND=5 COST_BANDS=31 COST_SECTIONS=3 COST_S=catenae::q15)
workload(31_3_rounded_meter_q4_27 cost.cpp COST_KIND=8 COST_BANDS=31 COST_SECTIONS=3 COST_S=catenae::q4_27)
workload(31_3_own_meter_q15 cost.cpp COST_KIND=9 COST_BANDS=31 COST_SECTIONS=3 COST_S=catenae::q15)
