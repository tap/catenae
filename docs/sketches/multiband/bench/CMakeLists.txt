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
#   sketch_probe_<set>     the size and stack probes that scripts/ceilings.py measures (probe_main.cpp,
#   sketch_stack_<set>     probes.toml): sketch_probes
#   sketchcheck            on the host, what the rows assume of one another (check_main.cpp)
#   sketchtables           on the host, writes bank_tables.h (tables_main.cpp), and sketchbus, which
#                          writes bus_tables.h (bus_main.cpp)
#
# A row or an image whose name ends in _patched, _channel or _left is built over the sketch's headers with
# that directory of patches/ applied, and the designers compiled over them; every other over the headers as
# they stand. They never meet in one image.

# The sketch's designers, with contraction off as catenae's compiled core is; and what an image links. The
# handler is an object library, so each image links it itself.
foreach(_of "" _patched _channel _left)
    add_library(sketch_compiled${_of} STATIC src/nodes.cpp src/crossover_design.cpp src/filter_bank_design.cpp)
    target_include_directories(sketch_compiled${_of} PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include${_of}")
    target_compile_options(sketch_compiled${_of} PRIVATE ${_catenae_stack_info})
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
    foreach(_of "" _patched _channel _left)
        target_link_libraries(sketch_bench${_of} INTERFACE sketch_catedyn)
        target_compile_definitions(sketch_bench${_of} INTERFACE SK_HAS_CATEDYN=1)
    endforeach()
else()
    set(_sketch_catedyn OFF)
endif()

add_custom_target(sketch_rows)
add_custom_target(sketch_images)
add_custom_target(sketch_small) # the rows run.sh counts at MinSizeRel too

# sketch_way(<target>): how the crossover's resting loop is compiled in it, by the end of its name.
function(sketch_way target)
    if(target MATCHES "_one$")
        target_compile_definitions(${target} PRIVATE SKETCH_CROSSOVER_SHARED_REST=2)
    elseif(target MATCHES "_inl$")
        target_compile_definitions(${target} PRIVATE SKETCH_CROSSOVER_SHARED_REST=0)
    elseif(target MATCHES "_nc$")
        target_compile_options(${target} PRIVATE -fno-ipa-cp)
    elseif(target MATCHES "_off$")
        target_compile_options(${target} PRIVATE -ffp-contract=off)
    endif()
endfunction()

# sketch_row(<name> <WHAT> [KEY=VALUE...]): sketch_main.cpp with SK_WHAT and each SK_<KEY> defined. A name
# that ends in _patched, _channel or _left is built over the patched headers, and one that ends in _novec with the
# compiler's vectorisers off. The crossover's resting loop is the header's, a function of each form that the
# compiler may copy, but in a name that ends in _one (one function of both forms, never copied), _inl (inlined
# into run()) or _nc (a function of each form, GCC told to copy none for a call's constants). One that ends in
# _off is built with contraction off, where every other row has the compiler's default.
function(sketch_row name what)
    set(_bench sketch_bench)
    if(name MATCHES "(_patched|_channel|_left)$")
        set(_bench sketch_bench${CMAKE_MATCH_1})
    endif()
    add_executable(catenae_sketch_${name} EXCLUDE_FROM_ALL sketch_main.cpp)
    target_compile_definitions(catenae_sketch_${name} PRIVATE SK_WHAT=SK_${what})
    foreach(_pair IN LISTS ARGN)
        target_compile_definitions(catenae_sketch_${name} PRIVATE SK_${_pair})
    endforeach()
    if(name MATCHES "_novec$")
        target_compile_options(catenae_sketch_${name} PRIVATE -fno-tree-vectorize -fno-tree-slp-vectorize)
    endif()
    sketch_way(catenae_sketch_${name})
    target_link_libraries(catenae_sketch_${name} PRIVATE ${_bench} catenae::trap_handler)
    add_dependencies(sketch_rows catenae_sketch_${name})
endfunction()

set(_forms steps:0 rest:1 ramp:2)

# The harness alone: a row's input made and its checksum folded, with no stage between.
foreach(_frames 1 8 64 512)
    sketch_row(harness_n${_frames} HARNESS FRAMES=${_frames})
endforeach()
foreach(_frames 1 64)
    sketch_row(harness_mono_n${_frames} HARNESS CH=1 FRAMES=${_frames})
endforeach()
sketch_row(harness_c8_n64 HARNESS CH=8)
sketch_row(harness_c16_n64 HARNESS CH=16)
sketch_row(harness_n64_novec HARNESS)

# The crossover, bare and as a chain of one: at calls of 64 frames in its three rows, and the two
# that rest at calls of 1, 8 and 512 frames too; both ways at 64 with no vectoriser; and ramping with a
# barrier between the channels (_patched) and a channel at a time (_channel). At one channel as a chain of
# one alone, at calls of 1 and 64.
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
        sketch_row(xoc_${_fname}_b${_b}_o${_o}_n64_novec CROSSOVER_CHAIN FORM=${_fid} BANDS=${_b} ORDER=${_o})
        sketch_row(xoc_${_fname}_b${_b}_o${_o}_ch1_n64 CROSSOVER_CHAIN FORM=${_fid} BANDS=${_b} ORDER=${_o} CH=1)
        if(NOT _fname STREQUAL "ramp")
            sketch_row(xoc_${_fname}_b${_b}_o${_o}_ch1_n1 CROSSOVER_CHAIN
                       FORM=${_fid} BANDS=${_b} ORDER=${_o} CH=1 FRAMES=1)
        endif()
        if(NOT _fname STREQUAL "steps")
            sketch_row(xoc_${_fname}_b${_b}_o${_o}_ch1_n64_novec CROSSOVER_CHAIN
                       FORM=${_fid} BANDS=${_b} ORDER=${_o} CH=1)
        endif()
    endforeach()
    sketch_row(xo_const_b${_b}_o${_o}_n64 CROSSOVER FORM=3 BANDS=${_b} ORDER=${_o})
    sketch_row(xoc_const_b${_b}_o${_o}_n64 CROSSOVER_CHAIN FORM=3 BANDS=${_b} ORDER=${_o})
    sketch_row(xoc_const_b${_b}_o${_o}_ch1_n64 CROSSOVER_CHAIN FORM=3 BANDS=${_b} ORDER=${_o} CH=1)
    foreach(_of patched channel)
        sketch_row(xo_ramp_b${_b}_o${_o}_n64_${_of} CROSSOVER FORM=2 BANDS=${_b} ORDER=${_o})
        sketch_row(xoc_ramp_b${_b}_o${_o}_n64_${_of} CROSSOVER_CHAIN FORM=2 BANDS=${_b} ORDER=${_o})
    endforeach()
endforeach()

# A ramp of 4,096 frames set again before every call, so that no frame of a row is a ramp's last; and the resting
# loop the other ways: the static form's design held where the compiler cannot see it and as a constant, and the
# moving form at rest.
foreach(_shape 2:4 3:4 4:4 5:4 8:4 2:8 3:8)
    string(REPLACE ":" ";" _s "${_shape}")
    list(GET _s 0 _b)
    list(GET _s 1 _o)
    sketch_row(xo_long_b${_b}_o${_o}_n64 CROSSOVER FORM=2 BANDS=${_b} ORDER=${_o} RAMP=4096)
    foreach(_frames 1 64)
        sketch_row(xoc_long_b${_b}_o${_o}_n${_frames} CROSSOVER_CHAIN
                   FORM=2 BANDS=${_b} ORDER=${_o} RAMP=4096 FRAMES=${_frames})
        sketch_row(xoc_long_b${_b}_o${_o}_ch1_n${_frames} CROSSOVER_CHAIN
                   FORM=2 BANDS=${_b} ORDER=${_o} RAMP=4096 FRAMES=${_frames} CH=1)
    endforeach()
    foreach(_way one inl nc)
        sketch_row(xo_steps_b${_b}_o${_o}_n64_${_way} CROSSOVER FORM=0 BANDS=${_b} ORDER=${_o})
        sketch_row(xo_const_b${_b}_o${_o}_n64_${_way} CROSSOVER FORM=3 BANDS=${_b} ORDER=${_o})
        sketch_row(xo_rest_b${_b}_o${_o}_n64_${_way} CROSSOVER FORM=1 BANDS=${_b} ORDER=${_o})
        sketch_row(xoc_steps_b${_b}_o${_o}_n64_${_way} CROSSOVER_CHAIN FORM=0 BANDS=${_b} ORDER=${_o})
        sketch_row(xoc_const_b${_b}_o${_o}_n64_${_way} CROSSOVER_CHAIN FORM=3 BANDS=${_b} ORDER=${_o})
    endforeach()
    foreach(_form steps const)
        add_dependencies(sketch_small catenae_sketch_xo_${_form}_b${_b}_o${_o}_n64
                                      catenae_sketch_xo_${_form}_b${_b}_o${_o}_n64_one)
    endforeach()
    # With nothing asked to be inlined, as the sketch stood before (patches/left): what the ask changes in
    # Release and at MinSizeRel.
    foreach(_form IN LISTS _forms)
        string(REPLACE ":" ";" _f "${_form}")
        list(GET _f 0 _fname)
        list(GET _f 1 _fid)
        sketch_row(xoc_${_fname}_b${_b}_o${_o}_n64_left CROSSOVER_CHAIN FORM=${_fid} BANDS=${_b} ORDER=${_o})
        sketch_row(xoc_${_fname}_b${_b}_o${_o}_ch1_n64_left CROSSOVER_CHAIN
                   FORM=${_fid} BANDS=${_b} ORDER=${_o} CH=1)
        sketch_row(xo_${_fname}_b${_b}_o${_o}_n64_left CROSSOVER FORM=${_fid} BANDS=${_b} ORDER=${_o})
        add_dependencies(sketch_small catenae_sketch_xoc_${_fname}_b${_b}_o${_o}_n64
                                      catenae_sketch_xoc_${_fname}_b${_b}_o${_o}_ch1_n64
                                      catenae_sketch_xoc_${_fname}_b${_b}_o${_o}_n64_left
                                      catenae_sketch_xo_${_fname}_b${_b}_o${_o}_n64_left)
    endforeach()
endforeach()

# crossover | band_sum and a multiband of gains, all of each a constant the compiler sees, and the same with the
# resting loop the other ways.
foreach(_b 2 3 4 8)
    sketch_row(mb_gain_const_b${_b} MULTIBAND_GAINS FORM=3 BANDS=${_b})
    sketch_row(split_sum_const_b${_b} SPLIT_SUM FORM=3 BANDS=${_b})
    foreach(_way one inl)
        sketch_row(split_sum_const_b${_b}_${_way} SPLIT_SUM FORM=3 BANDS=${_b})
        sketch_row(split_sum_steps_b${_b}_${_way} SPLIT_SUM FORM=0 BANDS=${_b})
        sketch_row(mb_gain_const_b${_b}_${_way} MULTIBAND_GAINS FORM=3 BANDS=${_b})
        sketch_row(mb_gain_steps_b${_b}_${_way} MULTIBAND_GAINS FORM=0 BANDS=${_b})
    endforeach()
endforeach()

# crossover | band_sum, and the multiband of gains, each form, and at rest in calls of 1 and at one channel; and
# of catedyn's compressor, at the example's threshold of -18 dB (mb_comp_) and at -40 (mb_comp40_), where every
# band of the noise is at work (check_main.cpp).
foreach(_form IN LISTS _forms)
    string(REPLACE ":" ";" _f "${_form}")
    list(GET _f 0 _fname)
    list(GET _f 1 _fid)
    foreach(_b 2 3 4 5 6 8)
        sketch_row(split_sum_${_fname}_b${_b} SPLIT_SUM FORM=${_fid} BANDS=${_b})
        sketch_row(mb_gain_${_fname}_b${_b} MULTIBAND_GAINS FORM=${_fid} BANDS=${_b})
        if(NOT _fname STREQUAL "ramp")
            sketch_row(split_sum_${_fname}_b${_b}_n1 SPLIT_SUM FORM=${_fid} BANDS=${_b} FRAMES=1)
            sketch_row(mb_gain_${_fname}_b${_b}_n1 MULTIBAND_GAINS FORM=${_fid} BANDS=${_b} FRAMES=1)
            sketch_row(split_sum_${_fname}_b${_b}_ch1 SPLIT_SUM FORM=${_fid} BANDS=${_b} CH=1)
            sketch_row(mb_gain_${_fname}_b${_b}_ch1 MULTIBAND_GAINS FORM=${_fid} BANDS=${_b} CH=1)
        endif()
    endforeach()
    sketch_row(split_sum_${_fname}_b3_o8 SPLIT_SUM FORM=${_fid} BANDS=3 ORDER=8)
    if(_sketch_catedyn)
        foreach(_b 2 3 4 5 6)
            sketch_row(mb_comp_${_fname}_b${_b} MULTIBAND_COMPRESSORS FORM=${_fid} BANDS=${_b})
            sketch_row(mb_comp40_${_fname}_b${_b} MULTIBAND_COMPRESSORS FORM=${_fid} BANDS=${_b} BUS=shapes::low_bus)
        endforeach()
        sketch_row(mb_comp_${_fname}_b3_o8 MULTIBAND_COMPRESSORS FORM=${_fid} BANDS=3 ORDER=8)
        sketch_row(mb_comp40_${_fname}_b3_o8 MULTIBAND_COMPRESSORS FORM=${_fid} BANDS=3 ORDER=8 BUS=shapes::low_bus)
    endif()
endforeach()
if(_sketch_catedyn)
    foreach(_b 2 3 4 5 6)
        sketch_row(mb_comp_ramp_b${_b}_patched MULTIBAND_COMPRESSORS FORM=2 BANDS=${_b})
    endforeach()
    sketch_row(mb_comp_ramp_b3_o8_patched MULTIBAND_COMPRESSORS FORM=2 BANDS=3 ORDER=8)
    # And a constant, with the resting loop each way.
    foreach(_shape 3:4: 4:4: 5:4: 3:8:_o8)
        string(REPLACE ":" ";" _s "${_shape}")
        list(GET _s 0 _b)
        list(GET _s 1 _o)
        list(GET _s 2 _tail)
        sketch_row(mb_comp_const_b${_b}${_tail} MULTIBAND_COMPRESSORS FORM=3 BANDS=${_b} ORDER=${_o})
        sketch_row(mb_comp40_const_b${_b}${_tail} MULTIBAND_COMPRESSORS FORM=3 BANDS=${_b} ORDER=${_o}
                   BUS=shapes::low_bus)
        foreach(_way one inl)
            sketch_row(mb_comp_const_b${_b}${_tail}_${_way} MULTIBAND_COMPRESSORS FORM=3 BANDS=${_b} ORDER=${_o})
            sketch_row(mb_comp_steps_b${_b}${_tail}_${_way} MULTIBAND_COMPRESSORS FORM=0 BANDS=${_b} ORDER=${_o})
        endforeach()
    endforeach()
endif()
if(_sketch_catedyn)
    sketch_row(compressor COMPRESSOR)
    # A constant compressor and a hidden one, and a multiband of each, where nothing is fused and where the
    # compiler may fuse a multiply and an add: the bits of the two differ on a board in the second alone.
    sketch_row(compressor_const COMPRESSOR FORM=3)
    sketch_row(compressor40 COMPRESSOR BUS=shapes::low_bus)
    sketch_row(compressor40_const COMPRESSOR FORM=3 BUS=shapes::low_bus)
    sketch_row(compressor_off COMPRESSOR)
    sketch_row(compressor_const_off COMPRESSOR FORM=3)
    sketch_row(mb_comp_steps_b3_off MULTIBAND_COMPRESSORS FORM=0 BANDS=3)
    sketch_row(mb_comp_const_b3_off MULTIBAND_COMPRESSORS FORM=3 BANDS=3)
    sketch_row(mb_comp40_steps_b3_off MULTIBAND_COMPRESSORS FORM=0 BANDS=3 BUS=shapes::low_bus)
    sketch_row(mb_comp40_const_b3_off MULTIBAND_COMPRESSORS FORM=3 BANDS=3 BUS=shapes::low_bus)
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
        sketch_row(meter_31x${_n}_ch${_ch}_left METER BANDS=31 SECTIONS=${_n} CH=${_ch})
    endforeach()
endforeach()

# The bank's two forms as a chain of one (the static form's rows of 64 frames are the ones above): at rest at calls
# of 1, 8, 64 and 512 frames; a new design before every call of 64, its ramp the call's length; one of 4,096 frames
# set again before every call of 1 and of 64, so that every frame ramps; and the static form as a constant. And
# bare at 64 frames, as the bank part's own rows are.
foreach(_ch 1 2)
    foreach(_bank 10:1 31:1 31:3)
        string(REPLACE ":" ";" _s "${_bank}")
        list(GET _s 0 _b)
        list(GET _s 1 _n)
        set(_at ${_b}x${_n}_ch${_ch})
        set(_is BANDS=${_b} SECTIONS=${_n} CH=${_ch})
        foreach(_frames 1 8 64 512)
            if(NOT _frames EQUAL 64)
                sketch_row(bank_${_at}_n${_frames} BANK FORM=0 FRAMES=${_frames} ${_is})
            endif()
            sketch_row(bank_rest_${_at}_n${_frames} BANK FORM=1 FRAMES=${_frames} ${_is})
        endforeach()
        sketch_row(bank_ramp_${_at}_n64 BANK FORM=2 ${_is})
        sketch_row(bank_long_${_at}_n1 BANK FORM=2 FRAMES=1 RAMP=4096 ${_is})
        sketch_row(bank_long_${_at}_n64 BANK FORM=2 RAMP=4096 ${_is})
        sketch_row(bank_bare_steps_${_at}_n64 BANK_BARE FORM=0 ${_is})
        sketch_row(bank_bare_rest_${_at}_n64 BANK_BARE FORM=1 ${_is})
        sketch_row(bank_bare_ramp_${_at}_n64 BANK_BARE FORM=2 ${_is})
        sketch_row(bank_const_${_at} BANK FORM=3 ${_is})
        sketch_row(bank_${_at}_left BANK FORM=0 ${_is})
        sketch_row(bank_rest_${_at}_n64_left BANK FORM=1 ${_is})
        sketch_row(bank_ramp_${_at}_n64_left BANK FORM=2 ${_is})
        add_dependencies(sketch_small catenae_sketch_bank_${_at} catenae_sketch_bank_rest_${_at}_n64
                                      catenae_sketch_bank_ramp_${_at}_n64 catenae_sketch_bank_${_at}_left
                                      catenae_sketch_bank_rest_${_at}_n64_left
                                      catenae_sketch_bank_ramp_${_at}_n64_left)
    endforeach()
endforeach()

# The rest that is counted at MinSizeRel: the harness, catenae's svf for scale, the holders, the multibands in
# their three rows and the meter.
add_dependencies(sketch_small catenae_sketch_harness_n64 catenae_sketch_harness_mono_n64
                              catenae_sketch_harness_c8_n64 catenae_sketch_svf4
                              catenae_sketch_each_band_b4 catenae_sketch_nested_b4 catenae_sketch_meter_31x1_ch1
                              catenae_sketch_meter_31x3_ch2)
foreach(_form steps rest ramp)
    foreach(_b 3 4 5)
        add_dependencies(sketch_small catenae_sketch_split_sum_${_form}_b${_b} catenae_sketch_mb_gain_${_form}_b${_b})
        if(_sketch_catedyn)
            add_dependencies(sketch_small catenae_sketch_mb_comp40_${_form}_b${_b})
        endif()
    endforeach()
endforeach()
if(_sketch_catedyn)
    add_dependencies(sketch_small catenae_sketch_mb_comp40_const_b3 catenae_sketch_mb_comp40_const_b4
                                  catenae_sketch_mb_comp40_const_b5)
endif()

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
    sketch_way(sketchcode_${name})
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
    foreach(_bank 10:1 31:1 31:3)
        string(REPLACE ":" ";" _s "${_bank}")
        list(GET _s 0 _b)
        list(GET _s 1 _n)
        sketch_code(bank_${_b}x${_n}_${_dname} CODE=2 FORM=0 BANDS=${_b} SECTIONS=${_n} SPEC=${_did})
        sketch_code(bank_ramps_${_b}x${_n}_${_dname} CODE=2 FORM=1 BANDS=${_b} SECTIONS=${_n} SPEC=${_did})
    endforeach()
    sketch_code(meter_31x1_${_dname} CODE=3 BANDS=31 SECTIONS=1 SPEC=${_did})
endforeach()
foreach(_b 2 4)
    foreach(_way one inl)
        sketch_code(xo_steps_b${_b}_table_${_way} CODE=1 FORM=0 BANDS=${_b} SPEC=0)
        sketch_code(xo_ramps_b${_b}_table_${_way} CODE=1 FORM=1 BANDS=${_b} SPEC=0)
    endforeach()
endforeach()
sketch_code(mb_gain_steps_b4_table CODE=4 FORM=0 BANDS=4 SPEC=0)
sketch_code(mb_gain_ramps_b4_table CODE=4 FORM=1 BANDS=4 SPEC=0)
sketch_code(svf_4_table CODE=5 SPEC=0)
sketch_code(with_double CODE=6 SPEC=0)

# The size and stack probes, made as bench/CMakeLists.txt makes the library's, for scripts/ceilings.py. The paint
# is deep enough for the designers' calls.
add_custom_target(sketch_probes)
foreach(_set crossover multiband filter_bank designers)
    string(TOUPPER ${_set} _probe_set)
    foreach(_kind probe:0 stack:1)
        string(REPLACE ":" ";" _k "${_kind}")
        list(GET _k 0 _kname)
        list(GET _k 1 _kid)
        set(_image sketch_${_kname}_${_set})
        add_executable(${_image} EXCLUDE_FROM_ALL probe_main.cpp)
        target_compile_definitions(${_image} PRIVATE SK_PROBE_${_probe_set}=1 CATENAE_PROBE_STACK=${_kid}
                                                     CATENAE_PROBE_PAINT_BYTES=16384)
        target_link_libraries(${_image} PRIVATE sketch_bench catenae::trap_handler)
        add_dependencies(sketch_probes ${_image})
    endforeach()
    target_link_options(sketch_probe_${_set} PRIVATE "LINKER:-Map=$<TARGET_FILE:sketch_probe_${_set}>.map")
    target_compile_options(sketch_stack_${_set} PRIVATE ${_catenae_stack_info})
endforeach()

add_executable(sketchsizes EXCLUDE_FROM_ALL sizes_main.cpp)
target_link_libraries(sketchsizes PRIVATE sketch_bench catenae::trap_handler)
add_dependencies(sketch_images sketchsizes)

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(sketchcheck EXCLUDE_FROM_ALL check_main.cpp)
    target_link_libraries(sketchcheck PRIVATE sketch_bench catenae::trap_handler catenae::contraction)
    add_executable(sketchtables EXCLUDE_FROM_ALL tables_main.cpp)
    target_link_libraries(sketchtables PRIVATE sketch_bench catenae::trap_handler)
    if(_sketch_catedyn)
        add_executable(sketchbus EXCLUDE_FROM_ALL bus_main.cpp)
        target_link_libraries(sketchbus PRIVATE sketch_bench catenae::trap_handler)
    endif()
endif()
