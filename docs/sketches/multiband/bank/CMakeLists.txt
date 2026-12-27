# Copyright 2026 Timothy Place
#
# The bank's part of the sketch: the filter bank's compiled designer, its tests and the band
# meter's, and the programs that print what README.md quotes.

sketch_add_sources(filter_bank_design.cpp)

sketch_add_tests(bank
                 SOURCES test_filter_bank.cpp test_filter_bank_ramp.cpp test_held_edge.cpp test_band_meter.cpp
                 TIMEOUT 600 EMULATED_TIMEOUT 3600)

# The bytes of a design under each way of holding it, and of the bank and the meter as built.
sketch_add_program(bank sizes SOURCES sizes.cpp RUN)
# The shapes a workload takes: each type the counts are asked of, made and run once.
sketch_add_program(bank shapes SOURCES shapes.cpp RUN)

# A band that moves under a tone, by the ramp's length, and what its words do between two designs: some
# half a minute, so it is built with the part and run by bank/motion.sh.
sketch_add_program(bank motion SOURCES motion.cpp)
# How loud a band is on the way between two designs, and what a move through designs between takes from
# it: some minutes, so it is built with the part and run by bank/between.sh.
sketch_add_program(bank between SOURCES between.cpp)

# What does not compile, and the words it is refused with: each source of refusals/ is a case that
# must fail with the message on its "// Expect: " line, and compiles as its own control, with
# CATENAE_CF_CONTROL defined, in the part's build. catenae's own helper makes them; the tests are
# compile_fail.bank_<case>, labelled bank too, so `./build.sh bank` runs them.
catenae_add_compile_fail_cases(sketch_bank DIRECTORY refusals LINK_LIBRARIES sketch sketch_warnings)
add_dependencies(sketch_part_bank sketch_bank_cf_controls)
file(GLOB _bank_refusals CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/refusals/*.cpp")
foreach(_case IN LISTS _bank_refusals)
    get_filename_component(_name "${_case}" NAME_WE)
    set_tests_properties(compile_fail.${_name} PROPERTIES LABELS "bank;compile_fail")
endforeach()

# A bank and a meter made in float at run time and run: on the host a program that returns 0, and
# on an Arm board an image catenae's link-stage gate reads, which must find no software double in
# it; and the same image with one design made in double, which the gate must refuse where double is
# software.
sketch_add_program(bank float_probe SOURCES float_probe.cpp RUN)
sketch_add_program(bank float_probe_with_double SOURCES float_probe.cpp DEFINITIONS SKETCH_PROBE_DOUBLE=1 RUN)
sketch_add_link_gate(bank float_probe)
sketch_add_link_gate(bank float_probe_with_double EXPECT_REFUSAL)

# A band against svf where the compiler may fuse a multiply and an add (contracted.cpp): the one
# target of the part that is not built with contraction off, on an x86-64 host alone, where the
# flag that gives the compiler the instruction is known. It is not a program of
# sketch_add_program(), which turns contraction off.
if(NOT CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_PROCESSOR MATCHES "x86_64|AMD64")
    add_executable(sketch_bank_contracted contracted.cpp)
    target_compile_options(sketch_bank_contracted PRIVATE -ffp-contract=fast -mfma)
    target_include_directories(sketch_bank_contracted PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(sketch_bank_contracted PRIVATE sketch sketch_warnings catenae::catenae catenae::trap_handler)
    add_dependencies(sketch_part_bank sketch_bank_contracted)
    add_test(NAME bank.contracted COMMAND sketch_bank_contracted)
    set_tests_properties(bank.contracted PROPERTIES LABELS bank)
endif()

# The counted rows (workload.cpp, ../count.sh): a frame of the 31 bands at three sections, and a
# table taken by from_table() on the thread that runs the bank; and what a table costs to make.
sketch_add_workload(bank bank_frames_31x3_f32 SOURCES workload.cpp DEFINITIONS SKETCH_BANK_FORM=0)
sketch_add_workload(bank bank_take_table_31x3_f32 SOURCES workload.cpp DEFINITIONS SKETCH_BANK_FORM=1)
foreach(_shape 10x1 31x1 31x3)
    string(REPLACE "x" ";" _pair ${_shape})
    list(GET _pair 0 _bands)
    list(GET _pair 1 _sections)
    sketch_add_workload(bank design_bank_${_shape}_f32 SOURCES workload.cpp
                        DEFINITIONS SKETCH_BANK_FORM=2 SKETCH_BANK_BANDS=${_bands} SKETCH_BANK_SECTIONS=${_sections})
endforeach()

# The ramping form's rows (ramp_workload.cpp): a call at rest beside the static form's, a frame of a
# running ramp and a ramp started, over 31 bands of three sections and 10 of one; and each way a new
# design could be noticed, over the 31.
set(_ramp_forms static resting running starting)
foreach(_shape 10x1 31x3)
    string(REPLACE "x" ";" _pair ${_shape})
    list(GET _pair 0 _bands)
    list(GET _pair 1 _sections)
    foreach(_form 0 1 2 3)
        list(GET _ramp_forms ${_form} _name)
        sketch_add_workload(bank bank_${_name}_${_shape}_f32 SOURCES ramp_workload.cpp
                            DEFINITIONS SKETCH_RAMP_FORM=${_form} SKETCH_RAMP_BANDS=${_bands}
                                        SKETCH_RAMP_SECTIONS=${_sections})
    endforeach()
endforeach()
set(_notice_forms words words_at_the_end memcmp stamp loop loop_with_words)
foreach(_form 0 1 2 3 4 5)
    list(GET _notice_forms ${_form} _name)
    math(EXPR _number "${_form} + 4")
    sketch_add_workload(bank bank_notice_${_name}_31x3_f32 SOURCES ramp_workload.cpp
                        DEFINITIONS SKETCH_RAMP_FORM=${_number})
endforeach()
