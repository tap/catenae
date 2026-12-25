# Copyright 2026 Timothy Place
#
# The sketch's counted rows, code images and byte counts, inside a copy of catenae's bench
# (apply.sh puts this file in COPY/bench/sketch; it is not read where it stands). A workload is made
# as catenae_add_icount() makes one, over catenae_bench_support and at the compiler's default
# contraction, under a prefix of its own:
#
#   catenae_sketch_<row>   a counted row (sketch_main.cpp), built by the target sketch_rows
#   sketchcode_<image>     an image that holds one stage and prints nothing (code_main.cpp), and
#   sketchsizes            the bytes of every type counted, printed (sizes_main.cpp): sketch_images
#   sketchcheck            on the host, what the rows assume of one another (check_main.cpp)
#   sketchtables           on the host, writes bank_tables.h (tables_main.cpp)
#
# A row or an image whose name ends in _patched or _channel is built over the sketch's headers with that
# directory of patches/ applied, and the designers compiled over them; every other over the headers as they
# stand. They never meet in one image.

# The sketch's designers, with contraction off as catenae's compiled core is; and what an image links. The
# handler is an object library, so each image links it itself.
foreach(_of "" _patched _channel)
    add_library(sketch_compiled${_of} STATIC src/nodes.cpp src/crossover_design.cpp src/filter_bank_design.cpp)
    target_include_directories(sketch_compiled${_of} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include${_of}")
    target_link_libraries(sketch_compiled${_of} PUBLIC catenae::catenae PRIVATE catenae::contraction)
    add_library(sketch_bench${_of} INTERFACE)
    target_include_directories(sketch_bench${_of} INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(sketch_bench${_of} INTERFACE sketch_compiled${_of} catenae_bench_support)
endforeach()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/catedyn/include/catedyn/compressor.h")
    set(_sketch_catedyn ON)
    add_library(sketch_catedyn STATIC catedyn/src/dynamics_design.cpp)
    target_include_directories(sketch_catedyn SYSTEM PUBLIC catedyn/include catedyn/examples)
    target_link_libraries(sketch_catedyn PUBLIC catenae::catenae PRIVATE catenae::contraction)
    foreach(_of "" _patched _channel)
        target_link_libraries(sketch_bench${_of} INTERFACE sketch_catedyn)
        target_compile_definitions(sketch_bench${_of} INTERFACE SK_HAS_CATEDYN=1)
    endforeach()
else()
    set(_sketch_catedyn OFF)
endif()

add_custom_target(sketch_rows)
add_custom_target(sketch_images)

# sketch_row(<name> <WHAT> [KEY=VALUE...]): sketch_main.cpp with SK_WHAT and each SK_<KEY> defined. A name
# that ends in _patched or _channel is built over the patched headers, one that ends in _novec with the
# compiler's vectorisers off, and one that ends in _inl with the crossover's resting loop inlined into its run().
function(sketch_row name what)
    set(_bench sketch_bench)
    if(name MATCHES "(_patched|_channel)$")
        set(_bench sketch_bench${CMAKE_MATCH_1})
    endif()
    add_executable(catenae_sketch_${name} EXCLUDE_FROM_ALL sketch_main.cpp)
    target_compile_definitions(catenae_sketch_${name} PRIVATE SK_WHAT=SK_${what})
    foreach(_pair IN LISTS ARGN)
        target_compile_definitions(catenae_sketch_${name} PRIVATE SK_${_pair})
    endforeach()
    if(name MATCHES "_novec$")
        target_compile_options(catenae_sketch_${name} PRIVATE -fno-tree-vectorize -fno-tree-slp-vectorize)
    elseif(name MATCHES "_inl$")
        target_compile_definitions(catenae_sketch_${name} PRIVATE SKETCH_CROSSOVER_SHARED_REST=0)
    endif()
    target_link_libraries(catenae_sketch_${name} PRIVATE ${_bench} catenae::trap_handler)
    add_dependencies(sketch_rows catenae_sketch_${name})
endfunction()

set(_forms steps:0 rest:1 ramp:2)

# The harness alone: a row's input made and its checksum folded, with no stage between.
foreach(_frames 1 8 64 512)
    sketch_row(harness_n${_frames} HARNESS FRAMES=${_frames})
endforeach()
sketch_row(harness_mono_n64 HARNESS CH=1)
sketch_row(harness_c8_n64 HARNESS CH=8)
sketch_row(harness_c16_n64 HARNESS CH=16)
sketch_row(harness_n64_novec HARNESS)

# The crossover, bare and as a chain of one: at calls of 64 frames in its three rows, and the two
# that rest at calls of 1, 8 and 512 frames too; bare at 64 with no vectoriser; and ramping with a
# barrier between the channels (_patched) and a channel at a time (_channel).
foreach(_shape 2:4 3:4 4:4 5:4 6:4 8:4 2:8 3:8 4:8 2:1 2:2 2:3)
    string(REPLACE ":" ";" _s "${_shape}")
    list(GET _s 0 _b)
    list(GET _s 1 _o)
    foreach(_form IN LISTS _forms)
        string(REPLACE ":" ";" _f "${_form}")
        list(GET _f 0 _fname)
        list(GET _f 1 _fid)
        foreach(_frames 1 8 64 512)
            if(_fname STREQUAL "ramp" AND NOT _frames EQUAL 64)
                continue()
            endif()
            sketch_row(xo_${_fname}_b${_b}_o${_o}_n${_frames} CROSSOVER
                       FORM=${_fid} BANDS=${_b} ORDER=${_o} FRAMES=${_frames})
            sketch_row(xoc_${_fname}_b${_b}_o${_o}_n${_frames} CROSSOVER_CHAIN
                       FORM=${_fid} BANDS=${_b} ORDER=${_o} FRAMES=${_frames})
        endforeach()
        sketch_row(xo_${_fname}_b${_b}_o${_o}_n64_novec CROSSOVER FORM=${_fid} BANDS=${_b} ORDER=${_o})
    endforeach()
    foreach(_of patched channel)
        sketch_row(xo_ramp_b${_b}_o${_o}_n64_${_of} CROSSOVER FORM=2 BANDS=${_b} ORDER=${_o})
    endforeach()
endforeach()

# A ramp of 4,096 frames set again before every call, so that no frame of a row is a ramp's last; and the static
# form with its resting loop inlined, held where the compiler cannot see it and as a constant.
foreach(_shape 2:4 3:4 4:4 5:4 8:4 2:8 3:8)
    string(REPLACE ":" ";" _s "${_shape}")
    list(GET _s 0 _b)
    list(GET _s 1 _o)
    sketch_row(xo_long_b${_b}_o${_o}_n64 CROSSOVER FORM=2 BANDS=${_b} ORDER=${_o} RAMP=4096)
    sketch_row(xo_steps_b${_b}_o${_o}_n64_inl CROSSOVER FORM=0 BANDS=${_b} ORDER=${_o})
    sketch_row(xo_const_b${_b}_o${_o}_n64_inl CROSSOVER FORM=3 BANDS=${_b} ORDER=${_o})
endforeach()

# The static form as a constant the compiler sees, which the rows above keep from it.
foreach(_b 2 3 4 8)
    sketch_row(xo_const_b${_b}_o4_n64 CROSSOVER FORM=3 BANDS=${_b})
    sketch_row(mb_gain_const_b${_b} MULTIBAND_GAINS FORM=3 BANDS=${_b})
endforeach()

# crossover | band_sum, and the multiband of gains, each form; and of catedyn's compressor.
foreach(_form IN LISTS _forms)
    string(REPLACE ":" ";" _f "${_form}")
    list(GET _f 0 _fname)
    list(GET _f 1 _fid)
    foreach(_b 2 3 4 5 6 8)
        sketch_row(split_sum_${_fname}_b${_b} SPLIT_SUM FORM=${_fid} BANDS=${_b})
        sketch_row(mb_gain_${_fname}_b${_b} MULTIBAND_GAINS FORM=${_fid} BANDS=${_b})
    endforeach()
    sketch_row(split_sum_${_fname}_b3_o8 SPLIT_SUM FORM=${_fid} BANDS=3 ORDER=8)
    if(_sketch_catedyn)
        foreach(_b 2 3 4 5 6)
            sketch_row(mb_comp_${_fname}_b${_b} MULTIBAND_COMPRESSORS FORM=${_fid} BANDS=${_b})
        endforeach()
        sketch_row(mb_comp_${_fname}_b3_o8 MULTIBAND_COMPRESSORS FORM=${_fid} BANDS=3 ORDER=8)
    endif()
endforeach()
if(_sketch_catedyn)
    foreach(_b 2 3 4 5 6)
        sketch_row(mb_comp_ramp_b${_b}_patched MULTIBAND_COMPRESSORS FORM=2 BANDS=${_b})
    endforeach()
    sketch_row(mb_comp_ramp_b3_o8_patched MULTIBAND_COMPRESSORS FORM=2 BANDS=3 ORDER=8)
endif()
if(_sketch_catedyn)
    sketch_row(compressor COMPRESSOR)
endif()
# Two bands as catedyn's tests/test_multiband.cpp composes them today, gains for its compressors.
sketch_row(today_gain_b2 TODAY BANDS=2)
# The same with each band's two sections in one biquad.
sketch_row(today_two_gain_b2 TODAY_TWO BANDS=2)
# catenae's svf of four sections, for scale, in this harness: held as the crossovers are, and a constant.
sketch_row(svf4 SVF4)
sketch_row(svf4_const SVF4 FORM=3)

foreach(_b 4 8)
    sketch_row(each_band_b${_b} EACH_BAND BANDS=${_b})
    sketch_row(nested_b${_b} NESTED BANDS=${_b})
    sketch_row(balanced_b${_b} BALANCED BANDS=${_b})
endforeach()

# The banks, and the meter under a tap over the 31 bands.
foreach(_ch 1 2)
    foreach(_bank 10:1 31:1 31:3 24:1)
        string(REPLACE ":" ";" _s "${_bank}")
        list(GET _s 0 _b)
        list(GET _s 1 _n)
        sketch_row(bank_${_b}x${_n}_ch${_ch} BANK BANDS=${_b} SECTIONS=${_n} CH=${_ch})
    endforeach()
    foreach(_n 1 3)
        sketch_row(meter_31x${_n}_ch${_ch} METER BANDS=31 SECTIONS=${_n} CH=${_ch})
    endforeach()
endforeach()

# The code images: one stage in main, its design a constant (table) or made there (spec).
function(sketch_code name)
    set(_bench sketch_bench)
    if(name MATCHES "_patched$")
        set(_bench sketch_bench_patched)
    endif()
    add_executable(sketchcode_${name} EXCLUDE_FROM_ALL code_main.cpp)
    foreach(_pair IN LISTS ARGN)
        target_compile_definitions(sketchcode_${name} PRIVATE SK_${_pair})
    endforeach()
    target_link_libraries(sketchcode_${name} PRIVATE ${_bench} catenae::trap_handler)
    add_dependencies(sketch_images sketchcode_${name})
endfunction()
sketch_code(none CODE=0)
foreach(_design table:0 spec:1)
    string(REPLACE ":" ";" _d "${_design}")
    list(GET _d 0 _dname)
    list(GET _d 1 _did)
    foreach(_form steps:0 ramps:1)
        string(REPLACE ":" ";" _f "${_form}")
        list(GET _f 0 _fname)
        list(GET _f 1 _fid)
        foreach(_b 2 4)
            sketch_code(xo_${_fname}_b${_b}_${_dname} CODE=1 FORM=${_fid} BANDS=${_b} SPEC=${_did})
            sketch_code(xo_${_fname}_b${_b}_${_dname}_patched CODE=1 FORM=${_fid} BANDS=${_b} SPEC=${_did})
        endforeach()
    endforeach()
    foreach(_n 1 3)
        sketch_code(bank_31x${_n}_${_dname} CODE=2 BANDS=31 SECTIONS=${_n} SPEC=${_did})
    endforeach()
    sketch_code(meter_31x1_${_dname} CODE=3 BANDS=31 SECTIONS=1 SPEC=${_did})
endforeach()
sketch_code(mb_gain_steps_b4_table CODE=4 FORM=0 BANDS=4 SPEC=0)
sketch_code(mb_gain_ramps_b4_table CODE=4 FORM=1 BANDS=4 SPEC=0)
sketch_code(svf_4_table CODE=5 SPEC=0)
sketch_code(with_double CODE=6 SPEC=0)

add_executable(sketchsizes EXCLUDE_FROM_ALL sizes_main.cpp)
target_link_libraries(sketchsizes PRIVATE sketch_bench catenae::trap_handler)
add_dependencies(sketch_images sketchsizes)

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(sketchcheck EXCLUDE_FROM_ALL check_main.cpp)
    target_link_libraries(sketchcheck PRIVATE sketch_bench catenae::trap_handler catenae::contraction)
    add_executable(sketchtables EXCLUDE_FROM_ALL tables_main.cpp)
    target_link_libraries(sketchtables PRIVATE sketch_bench catenae::trap_handler)
endif()
