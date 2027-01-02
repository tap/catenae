# Copyright 2026 Timothy Place
#
# The harness's binaries (CATENAE_BUILD_BENCH; bench/README.md has the policy):
#
#   catenae_icount_<scenario>   the instruction-count ratchet's workloads, one binary per
#                               scenario (bare-metal targets have no argv), counted under QEMU
#                               or callgrind by scripts/icount.py against baselines.json
#   catenae_probe_<set>         the size probes, linked with a map (scripts/ceilings.py), the
#                               sets and their calls workshop.toml's [ceilings.probes]
#   catenae_stack_<set>         the stack probes (scripts/ceilings.py)
#   catenae_gate_<fixture>      the link-stage gate's own fixtures, on the Arm legs
#                               (scripts/link_gate.py)
#   catenae_layout_<scenario>   the layout benchmark's workloads, counted but never gated
#                               (scripts/icount.py --prefix catenae_layout_ --report-only)
#
# "Host-class" is decided by CMAKE_SYSTEM_NAME (Generic is bare metal), never by
# CMAKE_CROSSCOMPILING: Hexagon is a cross build of a hosted target.
find_package(Python3 REQUIRED COMPONENTS Interpreter)

if(CMAKE_SYSTEM_NAME STREQUAL "Generic")
    set(_catenae_bare_metal ON)
else()
    set(_catenae_bare_metal OFF)
endif()
# GCC writes each function's frame and the call graph it compiled; the stack probes' static
# worst path reads them (bare-metal GCC only: clang has no -fcallgraph-info, and a hosted GCC's
# compile database feeds clang-tidy, whose clang front end rejects the flag).
if(_catenae_bare_metal AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    set(_catenae_stack_info -fstack-usage -fcallgraph-info=su)
    target_compile_options(catenae PRIVATE ${_catenae_stack_info})
endif()

add_library(catenae_bench_support INTERFACE)
target_include_directories(catenae_bench_support INTERFACE "${PROJECT_SOURCE_DIR}/tools/probe")
target_link_libraries(catenae_bench_support INTERFACE catenae::catenae catenae_test_warnings)

# --- The ratchet's workloads -------------------------------------------------------------
function(catenae_add_icount scenario source)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "DEFINITIONS")
    set(_target catenae_icount_${scenario})
    add_executable(${_target} ${source})
    target_compile_definitions(${_target} PRIVATE ${arg_DEFINITIONS})
    target_link_libraries(${_target} PRIVATE catenae_bench_support)
    # Off the bare-metal legs, CTest runs each workload twice and compares the DONE lines
    # (bench/icount/smoke.cmake); the counts are the ratchet job's.
    if(NOT _catenae_bare_metal)
        add_test(NAME bench.icount.${scenario}
                 COMMAND ${CMAKE_COMMAND} -DBINARY=$<TARGET_FILE:${_target}>
                         "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" -P ${CMAKE_CURRENT_SOURCE_DIR}/icount/smoke.cmake)
        set_tests_properties(bench.icount.${scenario} PROPERTIES LABELS bench)
    endif()
endfunction()

catenae_add_icount(version icount/version_main.cpp DEFINITIONS CATENAE_ICOUNT_BRACKET=0)
catenae_add_icount(callmax_version icount/version_main.cpp DEFINITIONS CATENAE_ICOUNT_BRACKET=1)

# The guide's "Stages and chains": the strip of examples/channel_strip.h as a chain, and as virtual
# nodes joined at run time (examples/run_time_graph.h), the strawman built here from its source.
catenae_add_icount(strip_chain icount/strip_main.cpp DEFINITIONS CATENAE_STRIP_GRAPH=0)
catenae_add_icount(strip_graph icount/strip_main.cpp DEFINITIONS CATENAE_STRIP_GRAPH=1)
foreach(_strip IN ITEMS strip_chain strip_graph)
    target_sources(catenae_icount_${_strip} PRIVATE "${PROJECT_SOURCE_DIR}/examples/run_time_graph.cpp")
    target_include_directories(catenae_icount_${_strip} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
if(NOT _catenae_bare_metal)
    # The same output, bit for bit: the two print one checksum.
    add_test(NAME bench.strip_chain_and_graph_agree
             COMMAND ${CMAKE_COMMAND} -DFIRST=$<TARGET_FILE:catenae_icount_strip_chain>
                     -DSECOND=$<TARGET_FILE:catenae_icount_strip_graph> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/icount/agree.cmake)
    set_tests_properties(bench.strip_chain_and_graph_agree PROPERTIES LABELS bench)
endif()

# C2's edges: 24-bit packed stereo off the wire and back, the c2 probe's path.
catenae_add_icount(edges icount/edges_main.cpp)
# The floating FFT (C4): a forward and an inverse over 2^20 samples, DspTap's rfft scenarios on
# catenae's plan; and the worst single transform.
catenae_add_icount(fft_f32_512 icount/fft_main.cpp DEFINITIONS CATENAE_FFT_T=float CATENAE_FFT_N=512)
catenae_add_icount(fft_f32_2048 icount/fft_main.cpp DEFINITIONS CATENAE_FFT_T=float CATENAE_FFT_N=2048)
catenae_add_icount(fft_f64_512 icount/fft_main.cpp DEFINITIONS CATENAE_FFT_T=double CATENAE_FFT_N=512)
catenae_add_icount(callmax_fft_f32_512 icount/fft_main.cpp
                   DEFINITIONS CATENAE_FFT_T=float CATENAE_FFT_N=512 CATENAE_ICOUNT_BRACKET=1)
# The fixed-point FFT (C6): q15's forward alone (D38), q31's fixed forward and block-floating
# inverse, and q31's worst single call.
catenae_add_icount(fft_q15_512 icount/fft_main.cpp DEFINITIONS CATENAE_FFT_T=catenae::q15 CATENAE_FFT_N=512)
catenae_add_icount(fft_q31_512 icount/fft_main.cpp DEFINITIONS CATENAE_FFT_T=catenae::q31 CATENAE_FFT_N=512)
catenae_add_icount(callmax_fft_q31_512 icount/fft_main.cpp
                   DEFINITIONS CATENAE_FFT_T=catenae::q31 CATENAE_FFT_N=512 CATENAE_ICOUNT_BRACKET=1)
# CM's: the same at 960 = 2^6 x 15, 20 ms at 48 kHz, and at 1024, the power of two above it, whose
# count per N log2 N the first is read against (docs/design/fft_lengths.md 5.6). The own float
# engine's alone: no back end takes 960.
if(CATENAE_FFT_F32 STREQUAL "own")
    catenae_add_icount(fft_f32_960 icount/fft_main.cpp DEFINITIONS CATENAE_FFT_T=float CATENAE_FFT_N=960)
    catenae_add_icount(fft_f32_1024 icount/fft_main.cpp DEFINITIONS CATENAE_FFT_T=float CATENAE_FFT_N=1024)
endif()
catenae_add_icount(recursive icount/recursive_main.cpp)
target_include_directories(catenae_icount_recursive PRIVATE "${PROJECT_SOURCE_DIR}/examples")
# C6's: the same cascade in q15 and q31, from their tables (examples/lowpass_table.h).
foreach(_kind IN ITEMS recursive_q15:1 recursive_q31:2)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/recursive_main.cpp DEFINITIONS CATENAE_RECURSIVE_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
# The same float path with ramped_butterworth where butterworth is: at rest, where its output is
# `recursive`'s, and with a new filter before every block, so that every frame is a ramp's.
foreach(_kind IN ITEMS ramped_biquad_rest:3 ramped_biquad_ramp:4)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/recursive_main.cpp DEFINITIONS CATENAE_RECURSIVE_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
# The q15 and q31 cascades saturating, and ramped at rest and ramping, beside `recursive_q15` and
# `recursive_q31`.
foreach(_kind IN ITEMS recursive_q15_saturating:5 recursive_q31_saturating:6 ramped_biquad_rest_q15:7
                       ramped_biquad_ramp_q15:8 ramped_biquad_rest_q31:9 ramped_biquad_ramp_q31:10)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/recursive_main.cpp DEFINITIONS CATENAE_RECURSIVE_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
# A cut of an odd order, a pole alone in its first section: at rest and with every frame in a ramp.
foreach(_kind IN ITEMS cut_f32:0 cut_ramp_f32:1 cut_q31:2 cut_ramp_q31:3)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/cuts_main.cpp DEFINITIONS CATENAE_CUTS_KIND=${_kid})
endforeach()
if(NOT _catenae_bare_metal)
    # At rest it is `biquad`, bit for bit, and a saturating cascade whose joints stay in their word
    # is the unchecked one: each pair prints one checksum.
    foreach(_pair IN ITEMS ramped_biquad_at_rest_is_recursive:recursive:ramped_biquad_rest
                           saturating_q15_is_unchecked:recursive_q15:recursive_q15_saturating
                           saturating_q31_is_unchecked:recursive_q31:recursive_q31_saturating
                           ramped_biquad_at_rest_is_recursive_q15:recursive_q15:ramped_biquad_rest_q15
                           ramped_biquad_at_rest_is_recursive_q31:recursive_q31:ramped_biquad_rest_q31)
        string(REPLACE ":" ";" _parts "${_pair}")
        list(GET _parts 0 _tname)
        list(GET _parts 1 _first)
        list(GET _parts 2 _second)
        add_test(NAME bench.${_tname}
                 COMMAND ${CMAKE_COMMAND} -DFIRST=$<TARGET_FILE:catenae_icount_${_first}>
                         -DSECOND=$<TARGET_FILE:catenae_icount_${_second}>
                         "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" -P ${CMAKE_CURRENT_SOURCE_DIR}/icount/agree.cmake)
        set_tests_properties(bench.${_tname} PROPERTIES LABELS bench)
    endforeach()
endif()
# What one recursive from_spec() costs, the worst single call (QEMU keys only): its card's numbers.
catenae_add_icount(callmax_design_cookbook icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_SECTIONS=0)
foreach(_order IN ITEMS 2 4 8 16)
    math(EXPR _sections "${_order} / 2")
    catenae_add_icount(callmax_design_butterworth_${_order} icount/design_main.cpp
                       DEFINITIONS CATENAE_DESIGN_SECTIONS=${_sections})
endforeach()
# A high-pass of an odd order or its type's own, by the spec's order, in float
# and in q31: an odd order's designs cost more than an even one's, so the largest type has a row too.
catenae_add_icount(callmax_design_cut icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_CUT=8)
catenae_add_icount(callmax_design_cut_16 icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_CUT=16)
catenae_add_icount(callmax_design_q31_cut icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_CUT=8 CATENAE_DESIGN_T=catenae::q31)
# The same of svf_design, a high-pass of an odd order asked of four sections.
catenae_add_icount(callmax_design_svf_cut icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_SVF=5)
catenae_add_icount(callmax_design_svf_cut_q31 icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_SVF=5 CATENAE_DESIGN_T=catenae::q31)
target_link_libraries(catenae_icount_callmax_design_svf_cut PRIVATE catenae::trap_handler)
target_link_libraries(catenae_icount_callmax_design_svf_cut_q31 PRIVATE catenae::trap_handler)
# One low cut of order 8 in q31 in each family, at 100 Hz and at 20 Hz of 48 kHz, where a low cut stands:
# the rows above stop at 1,350 Hz, and svf's count of its sums grows as the corner falls.
foreach(_hertz IN ITEMS 100 20)
    catenae_add_icount(callmax_design_q31_cut_${_hertz}hz icount/design_main.cpp
                       DEFINITIONS CATENAE_DESIGN_CUT=8 CATENAE_DESIGN_HERTZ=${_hertz} CATENAE_DESIGN_T=catenae::q31)
    catenae_add_icount(callmax_design_svf_cut_q31_${_hertz}hz icount/design_main.cpp
                       DEFINITIONS CATENAE_DESIGN_SVF=5 CATENAE_DESIGN_HERTZ=${_hertz} CATENAE_DESIGN_T=catenae::q31)
    target_link_libraries(catenae_icount_callmax_design_svf_cut_q31_${_hertz}hz PRIVATE catenae::trap_handler)
endforeach()
# CS's: svf_design's from_spec() in float and in double, checked by a tolerance (design_main.cpp).
# Where a design's value() is not inlined (MinSizeRel) its check stays; the library's handler
# traps.
catenae_add_icount(callmax_design_svf icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_SVF=1)
catenae_add_icount(callmax_design_svf_double icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_SVF=1 CATENAE_DESIGN_T=double)
target_link_libraries(catenae_icount_callmax_design_svf PRIVATE catenae::trap_handler)
target_link_libraries(catenae_icount_callmax_design_svf_double PRIVATE catenae::trap_handler)
# And in q31, the count of its sums among it; and the count alone of the three designs on the card.
catenae_add_icount(callmax_design_svf_q31 icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_SVF=1 CATENAE_DESIGN_T=catenae::q31)
target_link_libraries(catenae_icount_callmax_design_svf_q31 PRIVATE catenae::trap_handler)
foreach(_count IN ITEMS short:0 sharp:1 lowest:2)
    string(REPLACE ":" ";" _parts "${_count}")
    list(GET _parts 0 _cname)
    list(GET _parts 1 _cid)
    catenae_add_icount(callmax_design_svf_count_${_cname} icount/design_main.cpp
                       DEFINITIONS CATENAE_DESIGN_SVF=2 CATENAE_DESIGN_COUNT=${_cid} CATENAE_DESIGN_T=catenae::q31)
    target_link_libraries(catenae_icount_callmax_design_svf_count_${_cname} PRIVATE catenae::trap_handler)
endforeach()
# CC's: svf_controlled_design's from_spec() over a range, in float, double and q31, and the q31 count
# alone over the three ranges that reach up from the count's rows above.
catenae_add_icount(callmax_design_svf_ranged icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_SVF=3)
catenae_add_icount(callmax_design_svf_ranged_double icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_SVF=3 CATENAE_DESIGN_T=double)
catenae_add_icount(callmax_design_svf_ranged_q31 icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_SVF=3 CATENAE_DESIGN_T=catenae::q31)
foreach(_scenario IN ITEMS callmax_design_svf_ranged callmax_design_svf_ranged_double callmax_design_svf_ranged_q31)
    target_link_libraries(catenae_icount_${_scenario} PRIVATE catenae::trap_handler)
endforeach()
foreach(_count IN ITEMS short:0 sharp:1 lowest:2)
    string(REPLACE ":" ";" _parts "${_count}")
    list(GET _parts 0 _cname)
    list(GET _parts 1 _cid)
    catenae_add_icount(callmax_design_svf_ranged_count_${_cname} icount/design_main.cpp
                       DEFINITIONS CATENAE_DESIGN_SVF=4 CATENAE_DESIGN_COUNT=${_cid} CATENAE_DESIGN_T=catenae::q31)
    target_link_libraries(catenae_icount_callmax_design_svf_ranged_count_${_cname} PRIVATE catenae::trap_handler)
endforeach()
# A caller's own rows: bells an octave apart in a cascade of 1, 4 and 8 sections, whose latency,
# tails and residue the designer works out, in double for a biquad and in float for an svf.
foreach(_sections IN ITEMS 1 4 8)
    catenae_add_icount(callmax_design_biquad_rows_${_sections} icount/rows_design_main.cpp
                       DEFINITIONS CATENAE_ROWS_SECTIONS=${_sections})
    target_link_libraries(catenae_icount_callmax_design_biquad_rows_${_sections} PRIVATE catenae::trap_handler)
endforeach()
catenae_add_icount(callmax_design_biquad_rows_4_q31 icount/rows_design_main.cpp
                   DEFINITIONS CATENAE_ROWS_SECTIONS=4 CATENAE_ROWS_T=catenae::q31)
foreach(_sections IN ITEMS 1 4)
    catenae_add_icount(callmax_design_svf_rows_${_sections} icount/rows_design_main.cpp
                       DEFINITIONS CATENAE_ROWS_SVF=1 CATENAE_ROWS_SECTIONS=${_sections})
    target_link_libraries(catenae_icount_callmax_design_svf_rows_${_sections} PRIVATE catenae::trap_handler)
endforeach()
catenae_add_icount(callmax_design_svf_rows_1_q31 icount/rows_design_main.cpp
                   DEFINITIONS CATENAE_ROWS_SVF=1 CATENAE_ROWS_SECTIONS=1 CATENAE_ROWS_T=catenae::q31)
foreach(_scenario IN ITEMS callmax_design_biquad_rows_4_q31 callmax_design_svf_rows_1_q31)
    target_link_libraries(catenae_icount_${_scenario} PRIVATE catenae::trap_handler)
endforeach()
# CQ's: crossover_design's from_spec() in float at the bands and orders the crossover's rows run.
catenae_add_icount(callmax_design_crossover icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_CROSSOVER=1)
target_link_libraries(catenae_icount_callmax_design_crossover PRIVATE catenae::trap_handler)
# The same in Q4.27: the float designer over the fixed kernel's words.
catenae_add_icount(callmax_design_crossover_q4_27 icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_CROSSOVER=1 CATENAE_DESIGN_T=catenae::q4_27)
target_link_libraries(catenae_icount_callmax_design_crossover_q4_27 PRIVATE catenae::trap_handler)
# And in float at four bands of orders 2 and 3, whose Butterworths have a real pole and whose designer is
# a unit of its own, and at four of order 16, the longest path of the crossover's rows.
foreach(_design IN ITEMS pole:2 lr16:3)
    string(REPLACE ":" ";" _parts "${_design}")
    list(GET _parts 0 _dname)
    list(GET _parts 1 _did)
    catenae_add_icount(callmax_design_crossover_${_dname} icount/design_main.cpp
                       DEFINITIONS CATENAE_DESIGN_CROSSOVER=${_did})
    target_link_libraries(catenae_icount_callmax_design_crossover_${_dname} PRIVATE catenae::trap_handler)
endforeach()
# And filter_bank_design's from_spec() in float at the shapes the filter bank's rows run.
catenae_add_icount(callmax_design_filter_bank icount/design_main.cpp DEFINITIONS CATENAE_DESIGN_FILTER_BANK=1)
target_link_libraries(catenae_icount_callmax_design_filter_bank PRIVATE catenae::trap_handler)
# CS's: the state-variable filter at 1, 2 and 4 sections in float, steady and ramping; its
# design's value() and its run's checks as the design's above.
foreach(_sections IN ITEMS 1 2 4)
    catenae_add_icount(svf_${_sections} icount/svf_main.cpp
                       DEFINITIONS CATENAE_SVF_SECTIONS=${_sections} CATENAE_SVF_RAMP=0)
    catenae_add_icount(svf_ramp_${_sections} icount/svf_main.cpp
                       DEFINITIONS CATENAE_SVF_SECTIONS=${_sections} CATENAE_SVF_RAMP=1)
    target_link_libraries(catenae_icount_svf_${_sections} PRIVATE catenae::trap_handler)
    target_link_libraries(catenae_icount_svf_ramp_${_sections} PRIVATE catenae::trap_handler)
    # The same in q15, q31 and Q4.27, and in q31 a ramp whose every frame's a1 is a quotient.
    foreach(_format IN ITEMS q15 q31 q4_27)
        catenae_add_icount(svf_${_format}_${_sections} icount/svf_main.cpp
                           DEFINITIONS CATENAE_SVF_SECTIONS=${_sections} CATENAE_SVF_RAMP=0
                                       CATENAE_SVF_T=catenae::${_format} CATENAE_SVF_FIXED=1)
        catenae_add_icount(svf_ramp_${_format}_${_sections} icount/svf_main.cpp
                           DEFINITIONS CATENAE_SVF_SECTIONS=${_sections} CATENAE_SVF_RAMP=1
                                       CATENAE_SVF_T=catenae::${_format} CATENAE_SVF_FIXED=1)
        target_link_libraries(catenae_icount_svf_${_format}_${_sections} PRIVATE catenae::trap_handler)
        target_link_libraries(catenae_icount_svf_ramp_${_format}_${_sections} PRIVATE catenae::trap_handler)
    endforeach()
    catenae_add_icount(svf_jump_q31_${_sections} icount/svf_main.cpp
                       DEFINITIONS CATENAE_SVF_SECTIONS=${_sections} CATENAE_SVF_RAMP=2 CATENAE_SVF_T=catenae::q31
                                   CATENAE_SVF_FIXED=1)
    target_link_libraries(catenae_icount_svf_jump_q31_${_sections} PRIVATE catenae::trap_handler)
endforeach()
# The same at three sections in float, q15 and q31 (Q4.27's counts are q31's), and the filter of two
# sections as an order of a type of three, whose last passes its input.
catenae_add_icount(svf_3 icount/svf_main.cpp DEFINITIONS CATENAE_SVF_SECTIONS=3 CATENAE_SVF_RAMP=0)
catenae_add_icount(svf_ramp_3 icount/svf_main.cpp DEFINITIONS CATENAE_SVF_SECTIONS=3 CATENAE_SVF_RAMP=1)
catenae_add_icount(svf_idle_f32 icount/svf_main.cpp DEFINITIONS CATENAE_SVF_SECTIONS=3 CATENAE_SVF_IDLE=1)
catenae_add_icount(svf_idle_q31 icount/svf_main.cpp
                   DEFINITIONS CATENAE_SVF_SECTIONS=3 CATENAE_SVF_IDLE=1 CATENAE_SVF_T=catenae::q31
                               CATENAE_SVF_FIXED=1)
foreach(_format IN ITEMS q15 q31)
    foreach(_kind IN ITEMS svf:0 svf_ramp:1)
        string(REPLACE ":" ";" _parts "${_kind}")
        list(GET _parts 0 _kname)
        list(GET _parts 1 _kid)
        catenae_add_icount(${_kname}_${_format}_3 icount/svf_main.cpp
                           DEFINITIONS CATENAE_SVF_SECTIONS=3 CATENAE_SVF_RAMP=${_kid}
                                       CATENAE_SVF_T=catenae::${_format} CATENAE_SVF_FIXED=1)
        target_link_libraries(catenae_icount_${_kname}_${_format}_3 PRIVATE catenae::trap_handler)
    endforeach()
endforeach()
foreach(_scenario IN ITEMS svf_3 svf_ramp_3 svf_idle_f32 svf_idle_q31)
    target_link_libraries(catenae_icount_${_scenario} PRIVATE catenae::trap_handler)
endforeach()
# CC's: svf's cutoff at signal rate (svf_control_main.cpp): a slow control, a fast one and one at
# rest, at 1, 2 and 8 channels in float, q31 and q15, and one long ramp of the designed filter in
# float and q31 beside them.
foreach(_format IN ITEMS f32,float,0 q31,catenae::q31,1 q15,catenae::q15,1)
    string(REPLACE "," ";" _parts "${_format}")
    list(GET _parts 0 _fname)
    list(GET _parts 1 _ftype)
    list(GET _parts 2 _ffixed)
    foreach(_channels IN ITEMS 1 2 8)
        set(_kinds slow:0 fast:1 rest:2)
        if(NOT _fname STREQUAL "q15")
            list(APPEND _kinds long_ramp:3)
        endif()
        foreach(_kind IN LISTS _kinds)
            string(REPLACE ":" ";" _kparts "${_kind}")
            list(GET _kparts 0 _kname)
            list(GET _kparts 1 _kid)
            if(_kid EQUAL 3)
                set(_scenario svf_long_ramp_${_fname}_${_channels})
            else()
                set(_scenario svf_ctl_${_kname}_${_fname}_${_channels})
            endif()
            catenae_add_icount(${_scenario} icount/svf_control_main.cpp
                               DEFINITIONS CATENAE_SVF_CONTROL_KIND=${_kid} CATENAE_SVF_CONTROL_T=${_ftype}
                                           CATENAE_SVF_CONTROL_FIXED=${_ffixed} CATENAE_SVF_CONTROL_CH=${_channels})
            target_link_libraries(catenae_icount_${_scenario} PRIVATE catenae::trap_handler)
        endforeach()
    endforeach()
endforeach()
# C6's: the same designs in q31, their L-infinity scaling and Q2.30 rounding included.
catenae_add_icount(callmax_design_q31_cookbook icount/design_main.cpp
                   DEFINITIONS CATENAE_DESIGN_SECTIONS=0 CATENAE_DESIGN_T=catenae::q31)
foreach(_order IN ITEMS 2 4 8 16)
    math(EXPR _sections "${_order} / 2")
    catenae_add_icount(callmax_design_q31_butterworth_${_order} icount/design_main.cpp
                       DEFINITIONS CATENAE_DESIGN_SECTIONS=${_sections} CATENAE_DESIGN_T=catenae::q31)
endforeach()

# The FIR family (C3): the 63-tap low-pass of examples/fir_tables.h in float, double, Q15 and
# Q31 (the guide's "What arithmetic costs"); and what one FIR from_spec() costs, the worst single
# call (QEMU keys only): its card's numbers.
foreach(_format IN ITEMS f32:0 f64:1 q15:2 q31:3)
    string(REPLACE ":" ";" _parts "${_format}")
    list(GET _parts 0 _fname)
    list(GET _parts 1 _fid)
    catenae_add_icount(fir_${_fname} icount/fir_main.cpp DEFINITIONS CATENAE_FIR_FORMAT=${_fid})
    target_include_directories(catenae_icount_fir_${_fname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
foreach(_design IN ITEMS f32_63:0 q15_255:1 f32_1023:2)
    string(REPLACE ":" ";" _parts "${_design}")
    list(GET _parts 0 _dname)
    list(GET _parts 1 _did)
    catenae_add_icount(callmax_design_fir_${_dname} icount/fir_design_main.cpp DEFINITIONS CATENAE_FIR_DESIGN=${_did})
endforeach()

# The rate family (C3): PLAN.md 9.4's four-times overdrive (examples/overdrive.h), and up2 and
# down2 alone in float, Q15 and Q31.
foreach(_kind IN ITEMS overdrive:0 up2_f32:1 down2_f32:2 up2_q15:3 down2_q15:4 up2_q31:5 down2_q31:6)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/resample_main.cpp DEFINITIONS CATENAE_RESAMPLE_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()

# C6's: gain and mix in q31, each ramping when it changes.
catenae_add_icount(gain_mix_q31 icount/gain_mix_main.cpp)
# The guide's Fixed point: its codec path, a 20 Hz high-pass and a gain between 24-bit words, in q31
# and in float.
foreach(_kind IN ITEMS codec_path_q31:0 codec_path_f32:1)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/codec_path_main.cpp DEFINITIONS CATENAE_CODEC_PATH_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
# The generators (D55): a tone, white noise and pink noise at the head of a chain, and
# examples/test_signals.h's pilot under a programme, in float; and what the pink noise's from_spec()
# costs, the worst single call (guide: Test signals).
foreach(_kind IN ITEMS tone_f32:0 noise_f32:1 pink_noise_f32:2 pilot_f32:3 callmax_design_pink_noise:4)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/generators_main.cpp DEFINITIONS CATENAE_GENERATOR_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()

# Controls (D61): a stage whose level is a control, stereo in float, its run called bare and as a
# chain of one given the control by its stage and unit, and the chain's call split at frames 1, 16
# and 48 of each block of 64, as a host that takes an event there does. All five print one checksum.
set(_catenae_control_scenarios control_bare_f32 control_chain_f32)
catenae_add_icount(control_bare_f32 icount/control_main.cpp DEFINITIONS CATENAE_CONTROL_KIND=0)
catenae_add_icount(control_chain_f32 icount/control_main.cpp DEFINITIONS CATENAE_CONTROL_KIND=1)
foreach(_split IN ITEMS 1 16 48)
    catenae_add_icount(control_split_${_split}_f32 icount/control_main.cpp
                       DEFINITIONS CATENAE_CONTROL_KIND=2 CATENAE_CONTROL_SPLIT=${_split})
    list(APPEND _catenae_control_scenarios control_split_${_split}_f32)
endforeach()
foreach(_scenario IN LISTS _catenae_control_scenarios)
    target_link_libraries(catenae_icount_${_scenario} PRIVATE catenae::trap_handler)
    if(NOT _scenario STREQUAL "control_bare_f32" AND NOT _catenae_bare_metal)
        add_test(NAME bench.${_scenario}_agrees_with_bare
                 COMMAND ${CMAKE_COMMAND} -DFIRST=$<TARGET_FILE:catenae_icount_control_bare_f32>
                         -DSECOND=$<TARGET_FILE:catenae_icount_${_scenario}> "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}"
                         -P ${CMAKE_CURRENT_SOURCE_DIR}/icount/agree.cmake)
        set_tests_properties(bench.${_scenario}_agrees_with_bare PROPERTIES LABELS bench)
    endif()
endforeach()

# The units' stages (D61): octaves_to_frequency in float and in Q7.24, a frequency in q31, and
# offset in Q7.24, each a chain of one over a mono control.
foreach(_kind IN ITEMS octaves_f32:0 octaves_q7_24:1 offset_q7_24:2)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/octaves_main.cpp DEFINITIONS CATENAE_OCTAVES_KIND=${_kid})
endforeach()

# The queue (D69): items the size of a MIDI queue's slot pushed and taken, the queue filling
# every 50th round.
catenae_add_icount(queue_push_take icount/queue_main.cpp)
# The exchange (D74), over a stage as small as the question needs: 1000 turns of both sides, and the
# largest call of each kind, the audio thread's with nothing waiting, with a design waiting on a
# stage that steps and on one that fades, and the control thread's two.
foreach(_kind IN ITEMS exchange_turns:0 callmax_exchange_take_none:1 callmax_exchange_take:2
                       callmax_exchange_take_fade:3 callmax_exchange_slot:4 callmax_exchange_post:5)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/exchange_main.cpp DEFINITIONS CATENAE_EXCHANGE_KIND=${_kid})
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()
# The MIDI queue's producer side (D69): a byte through a receive interrupt's path, over the mixed
# stream and over F0 01 F6, a translation, a stamp and a stamp behind the latest buffer, each a call
# into the compiled core.
foreach(_kind IN ITEMS midi_isr_f32:1 midi_isr_two_f32:2 midi_translate:3 midi_stamp:4 midi_stamp_behind:5)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/midi_main.cpp DEFINITIONS CATENAE_MIDI_KIND=${_kid})
endforeach()
# The helper (D69): the voice, a ramped gain and the LFO example's filter, played from a MIDI queue
# with none, 1 and 16 packets a call, beside the voice's process() and the same calls split by hand.
foreach(_kind IN ITEMS midi_play_process_f32:1 midi_play_none_f32:2 midi_play_1_f32:3 midi_play_split_1_f32:4
                       midi_play_16_f32:5 midi_play_split_16_f32:6)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/midi_play_main.cpp DEFINITIONS CATENAE_MIDI_PLAY_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()

# The oscillator (D62): each shape free, under a frequency control and synced to a phasor, at 440
# and 7040 Hz of 48 kHz, stereo in float; and the saw at twice the rate into down2.
set(_catenae_oscillator_kinds)
set(_catenae_oscillator_id 0)
foreach(_hz IN ITEMS 440 7040)
    foreach(_mode IN ITEMS free fm sync)
        foreach(_shape IN ITEMS saw pulse triangle sine)
            if(_mode STREQUAL "free")
                list(APPEND _catenae_oscillator_kinds oscillator_${_shape}_${_hz}_f32:${_catenae_oscillator_id})
            else()
                list(APPEND _catenae_oscillator_kinds oscillator_${_shape}_${_mode}_${_hz}_f32:${_catenae_oscillator_id})
            endif()
            math(EXPR _catenae_oscillator_id "${_catenae_oscillator_id} + 1")
        endforeach()
    endforeach()
endforeach()
list(APPEND _catenae_oscillator_kinds oscillator_twice_f32:24)
foreach(_kind IN LISTS _catenae_oscillator_kinds)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/oscillator_main.cpp DEFINITIONS CATENAE_OSCILLATOR_KIND=${_kid})
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()

# The delay line (CL): each read at rest and in a fade, stereo float, Hermite's in three reads, and
# Hermite's in q31 and q15, its line a backing, whose length the reset checks, so each links the
# handler; and what its designer's from_spec() costs in float and in q31 (QEMU keys only).
foreach(_kind IN ITEMS delay_line_truncated_f32:0 delay_line_linear_f32:1 delay_line_hermite_f32:2
                       delay_line_truncated_fade_f32:3 delay_line_linear_fade_f32:4 delay_line_hermite_fade_f32:5
                       delay_line_hermite_three_f32:6 callmax_design_delay_line:7
                       delay_line_hermite_q31:8 delay_line_hermite_fade_q31:9 delay_line_hermite_three_q31:10
                       delay_line_hermite_q15:11 delay_line_hermite_fade_q15:12 callmax_design_delay_line_q31:13)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/delay_line_main.cpp DEFINITIONS CATENAE_DELAY_LINE_KIND=${_kid})
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()

# The feedback delay (CD): each read at rest, a glide, a ramp and the time a control, stereo float
# over the DC blocker, and Hermite's with svf's low-pass in the loop at a chunk of 8, its line a
# backing, so each links the handler; the worst call of its designer (QEMU keys only); and in q31
# Hermite's at rest, the glide, the ramp, the control and the designer, in q15 Hermite's and the glide.
foreach(_kind IN ITEMS feedback_delay_truncated_f32:0 feedback_delay_linear_f32:1 feedback_delay_hermite_f32:2
                       feedback_delay_glide_f32:3 feedback_delay_ramp_f32:4 feedback_delay_control_f32:5
                       feedback_delay_svf_f32:6 callmax_design_feedback_delay:7
                       feedback_delay_hermite_q31:8 feedback_delay_glide_q31:9 feedback_delay_ramp_q31:10
                       feedback_delay_control_q31:11 feedback_delay_hermite_q15:12 feedback_delay_glide_q15:13
                       callmax_design_feedback_delay_q31:14)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/feedback_delay_main.cpp DEFINITIONS CATENAE_FEEDBACK_DELAY_KIND=${_kid})
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()

# The multitap (CH): eight taps of mono float at rest and gliding in each read, and eight taking up
# new times every buffer, its line a backing, whose length the reset checks, so each links the
# handler; and what its designer's from_spec() costs (QEMU keys only); and in q31 the linear and
# Hermite reads at rest and gliding, the new times and the designer, in q15 Hermite's two.
foreach(_kind IN ITEMS multitap_truncated_f32:0 multitap_linear_f32:1 multitap_hermite_f32:2
                       multitap_glide_truncated_f32:3 multitap_glide_linear_f32:4 multitap_glide_hermite_f32:5
                       multitap_retime_f32:6 callmax_design_multitap:7
                       multitap_linear_q31:8 multitap_hermite_q31:9 multitap_glide_linear_q31:10
                       multitap_glide_hermite_q31:11 multitap_retime_q31:12 multitap_hermite_q15:13
                       multitap_glide_hermite_q15:14 callmax_design_multitap_q31:15)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/multitap_main.cpp DEFINITIONS CATENAE_MULTITAP_KIND=${_kid})
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()

# The crossover (CQ): the static form, and the moving one at rest and with a new design before every
# buffer, at 2, 4 and 5 bands of order 4 and 3 of order 8 in stereo float, 2 and 4 of order 4 in
# mono, the moving one ramping alone at 3 of order 4 and 2 of order 8, and the band sum behind one. And
# 4 bands of the other orders in stereo: 2, whose split is a section of Q 1/2 and whose all-pass is of
# first order; 3, whose split has both kinds of section; 16, as many sections as any; and 8 in the static
# form alone, which the guide's page reads beside them. A row of an odd order is named bw, for its
# Butterworth, and of an even one lr, for Linkwitz and Riley.
foreach(_shape IN ITEMS 4:2:2 4:4:2 4:5:2 8:3:2 4:2:1 4:4:1 4:3:2:ramp 8:2:2:ramp 2:4:2 3:4:2 16:4:2 8:4:2:steps)
    string(REPLACE ":" ";" _parts "${_shape}")
    list(GET _parts 0 _order)
    list(GET _parts 1 _bands)
    list(GET _parts 2 _channels)
    set(_kinds steps:0 rest:1 ramp:2)
    if(_shape MATCHES "ramp$")
        set(_kinds ramp:2)
    elseif(_shape MATCHES "steps$")
        set(_kinds steps:0)
    endif()
    math(EXPR _odd "${_order} % 2")
    set(_alignment lr)
    if(_odd)
        set(_alignment bw)
    endif()
    set(_row ${_alignment}${_order}_${_bands}_f32)
    if(_channels EQUAL 1)
        set(_row ${_alignment}${_order}_${_bands}_mono_f32)
    endif()
    foreach(_kind IN LISTS _kinds)
        string(REPLACE ":" ";" _kparts "${_kind}")
        list(GET _kparts 0 _kname)
        list(GET _kparts 1 _kid)
        catenae_add_icount(crossover_${_kname}_${_row} icount/crossover_main.cpp
                           DEFINITIONS CATENAE_CROSSOVER_KIND=${_kid} CATENAE_CROSSOVER_ORDER=${_order}
                                       CATENAE_CROSSOVER_BANDS=${_bands} CATENAE_CROSSOVER_CH=${_channels})
        target_link_libraries(catenae_icount_crossover_${_kname}_${_row} PRIVATE catenae::trap_handler)
    endforeach()
endforeach()
catenae_add_icount(crossover_sum_lr4_4_f32 icount/crossover_main.cpp DEFINITIONS CATENAE_CROSSOVER_SUM=1)
target_link_libraries(catenae_icount_crossover_sum_lr4_4_f32 PRIVATE catenae::trap_handler)
# The same in Q4.27, its three states each: 2, 4 and 8 bands of order 4, 3 of order 8 and 4 of order 16 in
# stereo and 2 of order 4 in mono, 8 because a side of its tree is a function of its own there; and the
# band sum.
foreach(_shape IN ITEMS 4:2:2 4:4:2 4:8:2 8:3:2 4:2:1 16:4:2)
    string(REPLACE ":" ";" _parts "${_shape}")
    list(GET _parts 0 _order)
    list(GET _parts 1 _bands)
    list(GET _parts 2 _channels)
    set(_row lr${_order}_${_bands}_q4_27)
    if(_channels EQUAL 1)
        set(_row lr${_order}_${_bands}_mono_q4_27)
    endif()
    foreach(_kind IN ITEMS steps:0 rest:1 ramp:2)
        string(REPLACE ":" ";" _kparts "${_kind}")
        list(GET _kparts 0 _kname)
        list(GET _kparts 1 _kid)
        catenae_add_icount(crossover_${_kname}_${_row} icount/crossover_main.cpp
                           DEFINITIONS CATENAE_CROSSOVER_KIND=${_kid} CATENAE_CROSSOVER_ORDER=${_order}
                                       CATENAE_CROSSOVER_BANDS=${_bands} CATENAE_CROSSOVER_CH=${_channels}
                                       CATENAE_CROSSOVER_T=catenae::q4_27)
        target_link_libraries(catenae_icount_crossover_${_kname}_${_row} PRIVATE catenae::trap_handler)
    endforeach()
endforeach()
catenae_add_icount(crossover_sum_lr4_4_q4_27 icount/crossover_main.cpp
                   DEFINITIONS CATENAE_CROSSOVER_SUM=1 CATENAE_CROSSOVER_T=catenae::q4_27)
target_link_libraries(catenae_icount_crossover_sum_lr4_4_q4_27 PRIVATE catenae::trap_handler)
if(NOT _catenae_bare_metal)
    # At rest the moving form is the static one, bit for bit: each pair prints one checksum.
    foreach(_row IN ITEMS lr4_2_f32 lr4_4_f32 lr4_5_f32 lr8_3_f32 lr4_2_mono_f32 lr4_4_mono_f32
                          lr2_4_f32 bw3_4_f32 lr16_4_f32
                          lr4_2_q4_27 lr4_4_q4_27 lr4_8_q4_27 lr8_3_q4_27 lr4_2_mono_q4_27 lr16_4_q4_27)
        add_test(NAME bench.crossover_at_rest_is_the_static_form_${_row}
                 COMMAND ${CMAKE_COMMAND} -DFIRST=$<TARGET_FILE:catenae_icount_crossover_steps_${_row}>
                         -DSECOND=$<TARGET_FILE:catenae_icount_crossover_rest_${_row}>
                         "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" -P ${CMAKE_CURRENT_SOURCE_DIR}/icount/agree.cmake)
        set_tests_properties(bench.crossover_at_rest_is_the_static_form_${_row} PROPERTIES LABELS bench)
    endforeach()
endif()

# A design read at a frequency (CE): one point in float of each kind that is read.
set(_kind 0)
foreach(_row IN ITEMS response_biquad_f32 group_delay_biquad_f32 response_svf_f32 group_delay_svf_f32 response_svf_q31
                      response_svf_control_f32 response_fir_63_f32 group_delay_fir_63_f32 response_fft_fir_64_f32)
    catenae_add_icount(${_row} icount/response_main.cpp DEFINITIONS CATENAE_RESPONSE_KIND=${_kind})
    target_link_libraries(catenae_icount_${_row} PRIVATE catenae::trap_handler)
    math(EXPR _kind "${_kind} + 1")
endforeach()

# The filter bank (CQ): the static form at ten octave bands and 31 third-octaves, one section and three,
# and the moving one at rest and with a new design before every buffer at 10 of one and 31 of three, one
# channel, in float; and the band meter over the static form's bands at each shape.
foreach(_shape IN ITEMS 10:1:ramps 10:3 31:1 31:3:ramps)
    string(REPLACE ":" ";" _parts "${_shape}")
    list(GET _parts 0 _bands)
    list(GET _parts 1 _sections)
    set(_kinds steps:0)
    if(_shape MATCHES "ramps$")
        list(APPEND _kinds rest:1 ramp:2)
    endif()
    foreach(_kind IN LISTS _kinds)
        string(REPLACE ":" ";" _kparts "${_kind}")
        list(GET _kparts 0 _kname)
        list(GET _kparts 1 _kid)
        set(_row filter_bank_${_kname}_${_bands}_${_sections}_f32)
        catenae_add_icount(${_row} icount/filter_bank_main.cpp
                           DEFINITIONS CATENAE_FILTER_BANK_KIND=${_kid} CATENAE_FILTER_BANK_BANDS=${_bands}
                                       CATENAE_FILTER_BANK_SECTIONS=${_sections})
        target_link_libraries(catenae_icount_${_row} PRIVATE catenae::trap_handler)
    endforeach()
    catenae_add_icount(band_meter_${_bands}_${_sections}_f32 icount/filter_bank_main.cpp
                       DEFINITIONS CATENAE_FILTER_BANK_KIND=3 CATENAE_FILTER_BANK_BANDS=${_bands}
                                   CATENAE_FILTER_BANK_SECTIONS=${_sections})
    target_link_libraries(catenae_icount_band_meter_${_bands}_${_sections}_f32 PRIVATE catenae::trap_handler)
endforeach()
if(NOT _catenae_bare_metal)
    # At rest the moving form is the static one, bit for bit: each pair prints one checksum.
    foreach(_row IN ITEMS 10_1_f32 31_3_f32)
        add_test(NAME bench.filter_bank_at_rest_is_the_static_form_${_row}
                 COMMAND ${CMAKE_COMMAND} -DFIRST=$<TARGET_FILE:catenae_icount_filter_bank_steps_${_row}>
                         -DSECOND=$<TARGET_FILE:catenae_icount_filter_bank_rest_${_row}>
                         "-DEMULATOR=${CMAKE_CROSSCOMPILING_EMULATOR}" -P ${CMAKE_CURRENT_SOURCE_DIR}/icount/agree.cmake)
        set_tests_properties(bench.filter_bank_at_rest_is_the_static_form_${_row} PROPERTIES LABELS bench)
    endforeach()
endif()

# The holder of bands (CQ): each_band of four and of eight stereo gains, and a multiband of three and
# of five stereo bands of gains behind a static crossover of order 4, in float.
foreach(_shape IN ITEMS each_band:0:4 each_band:0:8 multiband:1:3 multiband:1:5)
    string(REPLACE ":" ";" _parts "${_shape}")
    list(GET _parts 0 _name)
    list(GET _parts 1 _split)
    list(GET _parts 2 _bands)
    set(_row ${_name}_${_bands}_f32)
    catenae_add_icount(${_row} icount/multiband_main.cpp
                       DEFINITIONS CATENAE_MULTIBAND_SPLIT=${_split} CATENAE_MULTIBAND_BANDS=${_bands})
    target_link_libraries(catenae_icount_${_row} PRIVATE catenae::trap_handler)
endforeach()
# And the multiband of three in Q4.27 between two converts, a q31 signal in and out.
catenae_add_icount(multiband_3_q4_27 icount/multiband_main.cpp
                   DEFINITIONS CATENAE_MULTIBAND_SPLIT=1 CATENAE_MULTIBAND_BANDS=3 CATENAE_MULTIBAND_Q4_27=1)
target_link_libraries(catenae_icount_multiband_3_q4_27 PRIVATE catenae::trap_handler)

# The FFT FIR (C4): the 255-tap low-pass of examples/long_filter.h by fast convolution in a
# callback, the same taps frame by frame, the worst single callback, and what the spectrum's
# from_spec() costs (QEMU keys only for the last two).
foreach(_kind IN ITEMS fft_fir_f32:0:0 fir_f32_255:1:0 callmax_fft_fir_f32:0:1 callmax_design_fft_fir_f32_255:2:0
                      fft_fir_q31:3:0 callmax_fft_fir_q31:3:1)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    list(GET _parts 2 _bracket)
    catenae_add_icount(${_kname} icount/fft_fir_main.cpp
                       DEFINITIONS CATENAE_FFT_FIR_KIND=${_kid} CATENAE_ICOUNT_BRACKET=${_bracket})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()

# The analyzers (C5): the stereo bus's meters of examples/meters.h in float, and peak, RMS and
# correlation in Q15 and Q31; and what the peak programme meter's from_spec() costs (QEMU keys only).
foreach(_kind IN ITEMS meters_f32:0 meters_q15:1 meters_q31:2 ppm_q31:3)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/meters_main.cpp DEFINITIONS CATENAE_METERS_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
catenae_add_icount(callmax_design_ppm icount/ppm_design_main.cpp)
# Loudness and true peak (C5): the programme meters of examples/loudness.h in float, and true peak
# in Q15 and Q31; and what the K-weighting's from_spec() costs (QEMU keys only).
foreach(_kind IN ITEMS loudness_f32:0 true_peak_q15:1 true_peak_q31:2 loudness_q31:3)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/loudness_main.cpp DEFINITIONS CATENAE_LOUDNESS_KIND=${_kid})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
catenae_add_icount(callmax_design_k_weighting icount/k_weighting_design_main.cpp)
catenae_add_icount(callmax_design_k_weighting_q31 icount/k_weighting_design_main.cpp
                   DEFINITIONS CATENAE_K_T=catenae::q31)
# The transform domain (C5): PLAN.md 9.5's region of examples/spectral_gate.h in steady, and its
# worst single callback, one that completes a hop (QEMU keys only).
foreach(_kind IN ITEMS denoise_f32:0 callmax_denoise_f32:1)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _bracket)
    catenae_add_icount(${_kname} icount/denoise_main.cpp DEFINITIONS CATENAE_ICOUNT_BRACKET=${_bracket})
    target_include_directories(catenae_icount_${_kname} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()
# The fixed-point transform domain (C6): the q31 STFT pair of 512 every 128 in steady, and its
# worst single callback (QEMU keys only).
catenae_add_icount(stft_q31 icount/stft_q31_main.cpp DEFINITIONS CATENAE_ICOUNT_BRACKET=0)
catenae_add_icount(callmax_stft_q31 icount/stft_q31_main.cpp DEFINITIONS CATENAE_ICOUNT_BRACKET=1)
# A segment of the FFT's set (CM): the float STFT pair of 960 every 480 in steady, on the own
# float engine alone, as the FFT's rows at 960.
if(CATENAE_FFT_F32 STREQUAL "own")
    catenae_add_icount(stft_f32_960 icount/stft_f32_main.cpp)
endif()

# The asynchronous converter (C8): a stereo converter on the balanced bank, a callback's push and
# pull of 64 frames, in float, Q15 and Q31, and the float pull's worst single call (QEMU keys only).
foreach(_kind IN ITEMS async_f32:0 async_q15:1 async_q31:2 callmax_async_pull:3)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/async_main.cpp DEFINITIONS CATENAE_ASYNC_KIND=${_kid})
    # Where push and pull are not inlined (Hexagon), their boundary checks stay, and the image
    # needs a handler: the library's, which traps.
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()

# The synchronous converters (C7): rational's 2/3 stage and chain by 4, the recursive half-band up
# and down, its guard band filter, and bridge each way, at economy, 64 stereo frames a call, in
# float, Q15 and Q31; and four float stages' worst single call (QEMU keys only). CT's: the
# recursive stage by 3 up and down, the same way.
set(_converter_kinds
    two_thirds_f32:0 two_thirds_q15:1 two_thirds_q31:2 up_by4_f32:3 up_by4_q15:4 up_by4_q31:5
    iir_up2_f32:6 iir_up2_q15:7 iir_up2_q31:8 iir_down2_f32:9 iir_down2_q15:10 iir_down2_q31:11
    guard_band_f32:12 guard_band_q15:13 guard_band_q31:14 bridge_up_f32:15 bridge_up_q15:16 bridge_up_q31:17
    bridge_down_f32:18 bridge_down_q15:19 bridge_down_q31:20 callmax_two_thirds_f32:21
    callmax_iir_down2_f32:22 callmax_bridge_up_f32:23 callmax_bridge_down_f32:24
    iir_up3_f32:27 iir_up3_q15:28 iir_up3_q31:29 iir_down3_f32:30 iir_down3_q15:31 iir_down3_q31:32)
foreach(_kind IN LISTS _converter_kinds)
    string(REPLACE ":" ";" _parts "${_kind}")
    list(GET _parts 0 _kname)
    list(GET _parts 1 _kid)
    catenae_add_icount(${_kname} icount/converters_main.cpp DEFINITIONS CATENAE_CONVERTER_KIND=${_kid})
    # Where a stage's run is not inlined its checks may stay; the library's handler traps.
    target_link_libraries(catenae_icount_${_kname} PRIVATE catenae::trap_handler)
endforeach()

# --- The layout benchmark: interleaved against planar, informational (bench/layout/) --------
add_subdirectory(layout)

# --- The size and stack probes -----------------------------------------------------------
function(catenae_add_probe set source)
    set_property(GLOBAL APPEND PROPERTY CATENAE_PROBES ${set})
    set(_size catenae_probe_${set})
    add_executable(${_size} ${source})
    target_compile_definitions(${_size} PRIVATE CATENAE_PROBE_STACK=0)
    target_link_libraries(${_size} PRIVATE catenae_bench_support)
    target_link_options(${_size} PRIVATE "LINKER:-Map=$<TARGET_FILE:${_size}>.map")

    set(_stack catenae_stack_${set})
    add_executable(${_stack} ${source})
    target_compile_definitions(${_stack} PRIVATE CATENAE_PROBE_STACK=1)
    target_compile_options(${_stack} PRIVATE ${_catenae_stack_info})
    target_link_libraries(${_stack} PRIVATE catenae_bench_support)
endfunction()

catenae_add_probe(version probe/version_probe.cpp)
# C1's: the example chain (examples/channel_strip.h), whose memory, start-up and stack are pinned; the
# same strip as a desktop program writes it, one object on the heap, which the guide's "Where
# memory lives" measures against it; and every C1 stage in one float path, the link-stage
# gate's first probe image.
catenae_add_probe(strip probe/strip_probe.cpp)
catenae_add_probe(strip_object probe/strip_object_probe.cpp)
catenae_add_probe(c1 probe/c1_probe.cpp)
# C2's: the edges in one path, bytes in and out (the link-stage gate's image for the family).
catenae_add_probe(c2 probe/c2_probe.cpp)
# C4's: a float transform of 512 both ways from the constant tables, and a plan made at run
# time; the FFT family's image for the link-stage gate.
catenae_add_probe(fft probe/fft_probe.cpp)
# C6's: q15's and q31's transforms of 512 from the constant tables, and a q31 plan made at run
# time; the fixed-point FFT's image for the link-stage gate.
catenae_add_probe(fft_fixed probe/fft_fixed_probe.cpp)
# CM's: a float transform of 960 both ways from the constant tables, the own engine's alone.
if(CATENAE_FFT_F32 STREQUAL "own")
    catenae_add_probe(fft_set probe/fft_set_probe.cpp)
endif()
catenae_add_probe(recursive probe/recursive_probe.cpp)
# C6's: the fixed-point recursion from its tables, the gate's image; and its designers' cost.
catenae_add_probe(recursive_fixed probe/recursive_fixed_probe.cpp)
catenae_add_probe(designers_fixed probe/designers_fixed_probe.cpp)
# C6's: gain and mix in fixed point, the gate's image.
catenae_add_probe(gain_fixed probe/gain_fixed_probe.cpp)
catenae_add_probe(fir probe/fir_probe.cpp)
catenae_add_probe(overdrive probe/overdrive_probe.cpp)
# The generators' (D55): examples/test_signals.h's source and pilot, the gate's image.
catenae_add_probe(generators probe/generators_probe.cpp)
catenae_add_probe(fft_fir probe/fft_fir_probe.cpp)
catenae_add_probe(meters probe/meters_probe.cpp)
catenae_add_probe(loudness probe/loudness_probe.cpp)
catenae_add_probe(denoise probe/denoise_probe.cpp)
catenae_add_probe(designers probe/designers_probe.cpp)
# C8's: the asynchronous converter, a stereo float converter on the balanced bank; the
# converter's image for the link-stage gate.
catenae_add_probe(async probe/async_probe.cpp)
target_link_libraries(catenae_probe_async PRIVATE catenae::trap_handler) # as the workloads above
target_link_libraries(catenae_stack_async PRIVATE catenae::trap_handler)
# C7's: rational's three rate changes from 48 kHz, the recursive half-band's monitor path, and
# bridge each way, of examples/rate_within_a_family.h and between_44k1_and_48k.h, stereo, in
# float; the synchronous converters' images for the link-stage gate.
catenae_add_probe(rational probe/rational_probe.cpp)
catenae_add_probe(iir probe/iir_probe.cpp)
catenae_add_probe(bridge probe/bridge_probe.cpp)
# CT's: the recursive stage by 3 and its guard band filter, the codec path of
# examples/rate_within_a_family.h. A probe of its own, so that the `iir` probe's figures stay the
# half-band's.
catenae_add_probe(iir_thirdband probe/iir_thirdband_probe.cpp)
# CS's: a designer that works in float and the stage ramping to what it made, the first gated
# image that links a designer (D36 as D58 extends it).
catenae_add_probe(svf_float_designer probe/svf_float_designer_probe.cpp)
# And the stage alone, the filter of examples/filter_sweep.h from its table, a design posted
# through a mailbox and ramped to: the gate's image of the audio path, with no designer.
catenae_add_probe(svf probe/svf_probe.cpp)
# CC's: a tone made a control of octaves by gain and offset and taken to a frequency, in float.
catenae_add_probe(octaves probe/octaves_probe.cpp)
# And the filter whose cutoff is that control, examples/lfo_sweep.h's from its table.
catenae_add_probe(svf_control probe/svf_control_probe.cpp)
# D62's: a voice, a synced saw under a frequency control from a phasor, and a free pulse, in
# float, their designs constants.
catenae_add_probe(oscillator probe/oscillator_probe.cpp)
# D65's, the key: examples/ring_modulator.h's chains, the key delayed and the input band-limited
# and multiplied by it, a stage of the reader's own, in float, its low-pass the example's table.
catenae_add_probe(key probe/key_probe.cpp)
# D69's: examples/midi_voice.h's voice played from a queue by `play`, its handler setting the level
# and the pitch and writing the controls, and the producer's byte parsed, translated, stamped and
# pushed, in float, every design a constant.
catenae_add_probe(midi probe/midi_probe.cpp)
# D67's: a stereo Hermite delay line, its line a backing in static storage, its design made at run
# time in float and faded to. Its reset checks the backing's length at the boundary, so it links the
# handler.
catenae_add_probe(delay_line probe/delay_line_probe.cpp)
target_link_libraries(catenae_probe_delay_line PRIVATE catenae::trap_handler)
target_link_libraries(catenae_stack_delay_line PRIVATE catenae::trap_handler)
catenae_add_probe(feedback_delay probe/feedback_delay_probe.cpp)
target_link_libraries(catenae_probe_feedback_delay PRIVATE catenae::trap_handler)
target_link_libraries(catenae_stack_feedback_delay PRIVATE catenae::trap_handler)
# D68's in fixed point: the same in q31, its design made at run time in integers.
catenae_add_probe(feedback_delay_fixed probe/feedback_delay_fixed_probe.cpp)
target_link_libraries(catenae_probe_feedback_delay_fixed PRIVATE catenae::trap_handler)
target_link_libraries(catenae_stack_feedback_delay_fixed PRIVATE catenae::trap_handler)
# D72's: four stereo Hermite taps of one line in float, the line a backing in static storage, the
# design made at run time and glided to.
catenae_add_probe(multitap probe/multitap_probe.cpp)
target_link_libraries(catenae_probe_multitap PRIVATE catenae::trap_handler)
target_link_libraries(catenae_stack_multitap PRIVATE catenae::trap_handler)
# D72's in fixed point: the same in q31, its design made at run time in integers.
catenae_add_probe(multitap_fixed probe/multitap_fixed_probe.cpp)
target_link_libraries(catenae_probe_multitap_fixed PRIVATE catenae::trap_handler)
target_link_libraries(catenae_stack_multitap_fixed PRIVATE catenae::trap_handler)
# D76's, the crossover: a static one of three bands of order 4 from the example's table with the band
# sum behind it, and a moving one whose design is made on the target and ramped to, stereo, in float.
catenae_add_probe(crossover probe/crossover_probe.cpp)
# And in fixed point: the same in Q4.27, the static one from the table's words, the moving one's design
# made on the target in float.
catenae_add_probe(crossover_fixed probe/crossover_fixed_probe.cpp)
# D76's, the holder of bands: a static multiband of three stereo bands of gains, its crossover the
# example's table, in float.
catenae_add_probe(multiband probe/multiband_probe.cpp)
# D76's, the filter bank: the 31 third-octaves of the example's table, three sections a band, as a
# static bank, as one that ramps and as the band meter in a tap, one channel, in float.
catenae_add_probe(filter_bank probe/filter_bank_probe.cpp)
# A design read at a frequency: one point in float of each kind a float product reads, every design a
# constant.
catenae_add_probe(response probe/response_probe.cpp)
# A caller's own sections of the state-variable filter, made in float on the target, and a stage that
# ramps to them.
catenae_add_probe(svf_rows probe/svf_rows_probe.cpp)
foreach(_probe IN ITEMS rational iir bridge iir_thirdband svf_float_designer svf svf_control key midi
                        crossover crossover_fixed multiband filter_bank response svf_rows)
    target_include_directories(catenae_probe_${_probe} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
    target_include_directories(catenae_stack_${_probe} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
    target_link_libraries(catenae_probe_${_probe} PRIVATE catenae::trap_handler) # as the workloads above
    target_link_libraries(catenae_stack_${_probe} PRIVATE catenae::trap_handler)
endforeach()
foreach(_probe IN ITEMS catenae_probe_strip catenae_stack_strip catenae_probe_recursive catenae_stack_recursive
                        catenae_probe_recursive_fixed catenae_stack_recursive_fixed
                        catenae_probe_fir catenae_stack_fir catenae_probe_overdrive catenae_stack_overdrive
                        catenae_probe_fft_fir catenae_stack_fft_fir
                        catenae_probe_designers catenae_stack_designers catenae_probe_meters catenae_stack_meters
                        catenae_probe_loudness catenae_stack_loudness catenae_probe_denoise catenae_stack_denoise
                        catenae_probe_generators catenae_stack_generators
                        catenae_probe_designers_fixed catenae_stack_designers_fixed)
    target_include_directories(${_probe} PRIVATE "${PROJECT_SOURCE_DIR}/examples")
endforeach()

# --- The link-stage gates (D36, D22) -----------------------------------------------------
# The gate is scripts/link_gate.py over a named probe image, one per float stage family: C1's,
# catenae_probe_c1, and C2's, catenae_probe_c2, each of which must pass on every Arm leg. The gate also proves
# itself on two fixtures on every Arm leg: an image of float arithmetic passes,
# and one with a single product in double is refused where double is software (the M4, the
# M4F, the M33). Where the FPU has double precision (GCC's default for -mcpu=cortex-m55) a
# double product is an instruction and no routine, so the gate cannot see it: that limit is
# pinned as a test of its own rather than hidden.
if(_catenae_bare_metal AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm")
    include(CheckCXXSourceCompiles)
    check_cxx_source_compiles("
#if !(defined(__ARM_FP) && (__ARM_FP & 8))
#error double is software here
#endif
int main() { return 0; }" CATENAE_HARDWARE_DOUBLE)
    foreach(_fixture IN ITEMS float_only with_double)
        add_executable(catenae_gate_${_fixture} link_gate/${_fixture}.cpp)
        target_link_libraries(catenae_gate_${_fixture} PRIVATE catenae_test_warnings)
    endforeach()
    add_test(NAME link_gate.FloatImagePasses
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_gate_float_only>)
    add_test(NAME link_gate.C1ImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_c1>)
    add_test(NAME link_gate.C2ImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_c2>)
    add_test(NAME link_gate.FftImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_fft>)
    add_test(NAME link_gate.FftFixedImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_fft_fixed>)
    add_test(NAME link_gate.RecursiveImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_recursive>)
    # The fixed Schroeder section's audio path, with its design supplied by the caller.
    add_executable(catenae_gate_schroeder link_gate/schroeder.cpp)
    target_link_libraries(catenae_gate_schroeder PRIVATE catenae_bench_support catenae::trap_handler)
    add_test(NAME link_gate.SchroederImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_gate_schroeder>)
    # The band lists, made in float at run time: no double's arithmetic (CAT-BANDS-012).
    add_executable(catenae_gate_bands link_gate/bands.cpp)
    target_link_libraries(catenae_gate_bands PRIVATE catenae_bench_support catenae::trap_handler)
    add_test(NAME link_gate.BandsImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_gate_bands>)
    add_test(NAME link_gate.RecursiveFixedImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_recursive_fixed>)
    add_test(NAME link_gate.FirImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_fir>)
    add_test(NAME link_gate.OverdriveImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_overdrive>)
    add_test(NAME link_gate.GeneratorsImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_generators>)
    add_test(NAME link_gate.GainFixedImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_gain_fixed>)
    add_test(NAME link_gate.FftFirImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_fft_fir>)
    add_test(NAME link_gate.MetersImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_meters>)
    add_test(NAME link_gate.LoudnessImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_loudness>)
    add_test(NAME link_gate.DenoiseImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_denoise>)
    add_test(NAME link_gate.AsyncImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_async>)
    add_test(NAME link_gate.RationalImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_rational>)
    add_test(NAME link_gate.IirImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_iir>)
    add_test(NAME link_gate.IirThirdbandImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_iir_thirdband>)
    add_test(NAME link_gate.BridgeImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_bridge>)
    add_test(NAME link_gate.SvfFloatDesignerHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_svf_float_designer>)
    add_test(NAME link_gate.SvfImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_svf>)
    add_test(NAME link_gate.OctavesImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_octaves>)
    add_test(NAME link_gate.SvfControlImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_svf_control>)
    add_test(NAME link_gate.KeyImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_key>)
    add_test(NAME link_gate.MidiImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_midi>)
    add_test(NAME link_gate.DelayLineImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_delay_line>)
    add_test(NAME link_gate.FeedbackDelayImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_feedback_delay>)
    add_test(NAME link_gate.FeedbackDelayFixedImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_feedback_delay_fixed>)
    add_test(NAME link_gate.MultitapImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_multitap>)
    add_test(NAME link_gate.MultitapFixedImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_multitap_fixed>)
    add_test(NAME link_gate.CrossoverImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_crossover>)
    add_test(NAME link_gate.CrossoverFixedImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_crossover_fixed>)
    add_test(NAME link_gate.MultibandImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_multiband>)
    add_test(NAME link_gate.FilterBankImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_filter_bank>)
    add_test(NAME link_gate.ResponseImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_response>)
    # CAT-SVF-ROWS-010: a design made from a caller's rows in float.
    add_test(NAME link_gate.SvfRowsImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_svf_rows>)
    # CAT-CROSSOVER-030: the audio path of both forms alone holds no function of the maths library; the
    # probe above, whose designer calls some, is refused by the same pattern.
    set(_float_libm "^(tan|sin|cos|sincos|atan|atan2|exp|exp2|expm1|log|log2|log10|log1p|pow|sqrt|cbrt)f$|^__(ieee754|kernel)_")
    add_executable(catenae_gate_crossover_audio_path link_gate/crossover_audio_path.cpp)
    target_link_libraries(catenae_gate_crossover_audio_path PRIVATE catenae_bench_support catenae::trap_handler)
    add_test(NAME link_gate.CrossoverAudioPathLinksNoMathsLibrary
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --refuse ${_float_libm}
                     $<TARGET_FILE:catenae_gate_crossover_audio_path>)
    # CAT-RESPONSE-003: a reading calls no function of the maths library.
    add_test(NAME link_gate.ResponseImageLinksNoMathsLibrary
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     --refuse ${_float_libm} $<TARGET_FILE:catenae_probe_response>)
    add_test(NAME link_gate.ACrossoversDesignerLinksTheMathsLibrary
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --expect-refusal
                     --refuse ${_float_libm} $<TARGET_FILE:catenae_probe_crossover>)
    # CAT-CROSSOVER-DESIGN-017 at the orders whose Butterworth has a real pole, which the probe does not
    # hold: a float design of orders 3 and 6 made at run time, and the stage that ramps to it, link no
    # software double. And an image of orders 4 and 8, and the two probes, of order 4, hold no symbol of
    # those orders' designer, src/crossover_design_pole.cpp, which the same pattern finds in the first.
    set(_pole_designer "crossover_designed_with_pole|pole_tree|pole_numbers_of|pole_held_of")
    foreach(_image IN ITEMS poles:3:6 pairs:4:8)
        string(REPLACE ":" ";" _parts "${_image}")
        list(GET _parts 0 _iname)
        list(GET _parts 1 _first)
        list(GET _parts 2 _second)
        add_executable(catenae_gate_crossover_${_iname} link_gate/crossover_designer.cpp)
        target_compile_definitions(catenae_gate_crossover_${_iname} PRIVATE CATENAE_GATE_CROSSOVER_FIRST=${_first}
                                                                            CATENAE_GATE_CROSSOVER_SECOND=${_second})
        target_link_libraries(catenae_gate_crossover_${_iname} PRIVATE catenae_bench_support catenae::trap_handler)
    endforeach()
    add_test(NAME link_gate.CrossoverWithARealPoleHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_gate_crossover_poles>)
    add_test(NAME link_gate.CrossoversOfPairsLinkNoPoleDesigner
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --refuse ${_pole_designer}
                     $<TARGET_FILE:catenae_gate_crossover_pairs> $<TARGET_FILE:catenae_probe_crossover>
                     $<TARGET_FILE:catenae_probe_crossover_fixed>)
    add_test(NAME link_gate.ACrossoverWithARealPoleLinksItsDesigner
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --expect-refusal
                     --refuse ${_pole_designer} $<TARGET_FILE:catenae_gate_crossover_poles>)
    # CAT-FILTER-BANK-024 and CAT-BAND-METER-011: the filter bank's and the band meter's, the same way;
    # their float designers, which the probe does not hold, link no software double either. The double
    # path is asked of the maths library alone.
    foreach(_image IN ITEMS audio_path double_path designer)
        add_executable(catenae_gate_filter_bank_${_image} link_gate/filter_bank_${_image}.cpp)
        target_link_libraries(catenae_gate_filter_bank_${_image} PRIVATE catenae_bench_support catenae::trap_handler)
    endforeach()
    add_test(NAME link_gate.FilterBankAudioPathLinksNoMathsLibrary
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --refuse ${_float_libm}
                     $<TARGET_FILE:catenae_gate_filter_bank_audio_path>)
    add_test(NAME link_gate.FilterBankDoublePathLinksNoMathsLibrary
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --maths
                     $<TARGET_FILE:catenae_gate_filter_bank_double_path>)
    add_test(NAME link_gate.FilterBankDesignerHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_gate_filter_bank_designer>)
    add_test(NAME link_gate.AFilterBanksDesignerLinksTheMathsLibrary
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --expect-refusal
                     --refuse ${_float_libm} $<TARGET_FILE:catenae_gate_filter_bank_designer>)
    # CAT-OSCILLATOR-017: a float voice whose designs are constants links no software double; an
    # oscillator whose design is made at run time links what realises its frequency, where double
    # is software.
    add_test(NAME link_gate.OscillatorImageHasNoSoftwareDouble
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                     $<TARGET_FILE:catenae_probe_oscillator>)
    add_executable(catenae_gate_oscillator_retuned link_gate/oscillator_retuned.cpp)
    target_link_libraries(catenae_gate_oscillator_retuned PRIVATE catenae_bench_support catenae::trap_handler)
    # CAT-FFT-012: the images whose transforms are constant plans at powers of two (the spectral
    # gate's, the long filter's) hold no symbol of the transform at the lengths with a factor 3 or
    # 5; the fft probe, whose plan made at run time reaches either, holds it, which shows the
    # pattern finds the path where it is. The own float engine's alone.
    if(CATENAE_FFT_F32 STREQUAL "own")
        set(_mixed_path "run_(forward|inverse)_mixed|5mixedI[fd]E")
        add_test(NAME link_gate.PowerOfTwoFftImagesLinkNoMixedPath
                 COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --refuse ${_mixed_path}
                         $<TARGET_FILE:catenae_probe_denoise> $<TARGET_FILE:catenae_probe_fft_fir>)
        add_test(NAME link_gate.APlanMadeAtRunTimeLinksTheMixedPath
                 COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --expect-refusal
                         --refuse ${_mixed_path} $<TARGET_FILE:catenae_probe_fft>)
        add_test(NAME link_gate.FftSetImageHasNoSoftwareDouble
                 COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                         $<TARGET_FILE:catenae_probe_fft_set>)
    endif()
    # The second gate, no heap: no object of the compiled core and no probe's translation unit
    # references an allocator, read from the symbols each leaves undefined (scripts/link_gate.py
    # --allocators). The strawman of the guide's "Where memory lives", the strip as a desktop
    # program writes it, one object on the heap, is the gate's own proof: it must be refused.
    get_property(_probes GLOBAL PROPERTY CATENAE_PROBES)
    list(REMOVE_ITEM _probes strip_object)
    set(_probe_objects $<TARGET_OBJECTS:catenae_gate_schroeder> $<TARGET_OBJECTS:catenae_gate_bands>)
    foreach(_probe IN LISTS _probes)
        list(APPEND _probe_objects $<TARGET_OBJECTS:catenae_probe_${_probe}>)
    endforeach()
    add_test(NAME link_gate.CoreAndProbesReferenceNoAllocator
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --allocators
                     --nm ${CMAKE_NM} $<TARGET_FILE:catenae> $<TARGET_OBJECTS:catenae_trap_handler> ${_probe_objects})
    add_test(NAME link_gate.TheHeapStrawmanIsRefused
             COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --allocators --expect-refusal
                     --nm ${CMAKE_NM} $<TARGET_OBJECTS:catenae_probe_strip_object>)
    if(CATENAE_HARDWARE_DOUBLE)
        add_test(NAME link_gate.HardwareDoubleIsInvisible
                 COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py
                         $<TARGET_FILE:catenae_gate_with_double>)
    else()
        add_test(NAME link_gate.SoftwareDoubleIsRefused
                 COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --expect-refusal
                         $<TARGET_FILE:catenae_gate_with_double>)
        add_test(NAME link_gate.AnOscillatorRetunedAtRunTimeLinksSoftwareDouble
                 COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/link_gate.py --expect-refusal
                         $<TARGET_FILE:catenae_gate_oscillator_retuned>)
    endif()
    get_property(_gate_tests DIRECTORY PROPERTY TESTS)
    list(FILTER _gate_tests INCLUDE REGEX "^link_gate[.]")
    set_tests_properties(${_gate_tests} PROPERTIES LABELS link_gate)
endif()
