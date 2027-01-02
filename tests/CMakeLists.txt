# Copyright 2026 Timothy Place
#
# The battery, GoogleTest 1.14 at a pinned commit, each image made by catenae_add_test_image() of
# cmake/catenae_testing.cmake, the test support catenae offers a project that builds it: hosted,
# an image's tests are registered one by one; on the bare-metal legs, each image is one CTest test
# judged on what it prints. The registration helper was carried from DspTap's tests/CMakeLists.txt
# (NOTICE.md). Each image takes the generic harness, the check trap and the instruments from
# catenae::test_support.

# The battery. Adding a source here puts its suites on every leg, the QEMU legs included; the
# MAIN_FILTER (none yet) is the list of what an emulated leg builds and does not run, each entry a
# budget decision written next to it. A test an emulated leg does not build at all is compiled out
# in its own file under CATENAE_TEST_EMULATED, its reason written there.
catenae_add_test_image(catenae_tests
    SOURCES
        test_analysis.cpp
        test_biquad.cpp
        test_biquad_design.cpp
        test_biquad_fixed.cpp
        test_biquad_kernel.cpp
        test_chain.cpp
        test_chain_composition.cpp
        test_check.cpp
        test_compiler.cpp
        test_convert.cpp
        test_convert_shift.cpp
        test_delay.cpp
        test_dither.cpp
        test_expected.cpp
        test_feeding.cpp
        test_fft.cpp
        test_fft_backend.cpp
        test_fft_fixed.cpp
        test_fft_fir.cpp
        test_fft_fir_design.cpp
        test_fir.cpp
        test_fir_design.cpp
        test_fir_kernel.cpp
        test_fwd.cpp
        test_namespace.cpp
        test_fwd_alone.cpp
        test_gain.cpp
        test_gain_mix_fixed.cpp
        test_handoff.cpp
        test_harness.cpp
        test_interleave.cpp
        test_log_domain.cpp
        test_junction_traits.cpp
        test_mailbox.cpp
        test_map.cpp
        test_mix.cpp
        test_oversample.cpp
        test_pack.cpp
        test_parallel.cpp
        test_planar_section.cpp
        test_port.cpp
        test_ratio.cpp
        test_resample.cpp
        test_sample_format.cpp
        test_sample_traits.cpp
        test_sanitize.cpp
        test_schroeder_allpass.cpp
        test_span.cpp
        test_stage_traits.cpp
        test_steady.cpp
        test_stft.cpp
        test_table_view.cpp
        test_unpack.cpp
        test_version.cpp
        test_window.cpp
        test_wire.cpp
        # The guide's stages of its own (examples/difference.h, examples/amplifier.h,
        # examples/ring_modulator.h) and the spectral gate of PLAN.md 9.5
        # (examples/spectral_gate.h): their batteries run with this one.
        ../examples/amplifier_battery.cpp
        ../examples/difference_battery.cpp
        ../examples/ring_modulator_battery.cpp
        ../examples/spectral_gate_battery.cpp)
# On a bare-metal leg a timer interrupt is one side of a mailbox and a junction (PLAN.md 7.3).
if(CATENAE_BARE_METAL)
    target_sources(catenae_tests PRIVATE bare_metal/interrupt.cpp)
endif()
# The FFT battery sweeps to 2^20 hosted. Lengths above 65536 are the hosted legs' only: under
# Hexagon's emulator it stops at 65536, and a bare-metal leg's RAM holds no 65536-point double frame, nor its flash every table, so it
# stops at 4096.
if(CATENAE_BARE_METAL)
    target_compile_definitions(catenae_tests PRIVATE CATENAE_TEST_MAX_FFT_N=4096)
elseif(CMAKE_CROSSCOMPILING)
    target_compile_definitions(catenae_tests PRIVATE CATENAE_TEST_MAX_FFT_N=65536)
endif()
# The battery's support (its check_failed, the generic harness) and the fixture stages.
target_include_directories(catenae_tests PRIVATE support fixtures ../examples)
# The message-passing test needs a second thread: hosted builds that have one.
if(Threads_FOUND)
    target_compile_definitions(catenae_tests PRIVATE CATENAE_TEST_THREADS)
    target_link_libraries(catenae_tests PRIVATE Threads::Threads)
endif()
# test_version.cpp pins include/catenae/version.h to the build's project() version.
target_compile_definitions(catenae_tests PRIVATE
    CATENAE_TEST_PROJECT_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    CATENAE_TEST_PROJECT_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    CATENAE_TEST_PROJECT_VERSION_PATCH=${PROJECT_VERSION_PATCH})

# The converters' references (C7): their pins' fingerprints and scipy's vectors, every stage
# of each in every format they pin. An image of their own, on every leg as the battery is: with
# the battery they pass the M55's 2 MB of code and 512 KB of ITCM, and Hexagon's 8 MB branch reach.
catenae_add_test_image(catenae_tests_reference
    SOURCES
        test_rational_reference_balanced.cpp
        test_rational_reference_economy.cpp
        test_rational_reference_super_economy.cpp
        test_rational_chain_reference_balanced.cpp
        test_rational_chain_reference_economy.cpp
        test_rational_chain_reference_super_economy.cpp
        test_rational_chain_reference_transparent.cpp
        test_rational_matrix.cpp
        test_rational_reference_transparent.cpp
        test_rational_scipy.cpp)
target_include_directories(catenae_tests_reference PRIVATE support fixtures)

# rational's quality on its own output (the audit of 2026-12-01, findings 15 and 16): the
# coverage matrix's tone battery, the low-band round trip, the formats' floors, saturation and
# non-finite input, carried from SampleRateTap's batteries. An image of its own, as the references
# are: the reference image is near the M55's code limit.
catenae_add_test_image(catenae_tests_rational_quality
    SOURCES
        test_rational_fixed_point.cpp
        test_rational_latency_and_gain.cpp
        test_rational_low_band.cpp
        test_rational_matrix_quality_balanced.cpp
        test_rational_matrix_quality_economy.cpp
        test_rational_matrix_quality_super_economy.cpp
        test_rational_matrix_quality_transparent.cpp
        test_rational_non_finite.cpp
        test_rational_saturation.cpp)
target_include_directories(catenae_tests_rational_quality PRIVATE support fixtures)

# The generators (CG): the contract, the stages that hold one, and the test signals. An image
# of their own, as the references are, so that the battery's stays within the M55's.
catenae_add_test_image(catenae_tests_generators
    SOURCES
        test_emit.cpp
        test_generator_traits.cpp
        test_impulse_train.cpp
        test_noise.cpp
        test_pink_noise.cpp
        test_tone.cpp
        test_xorshift.cpp)
target_include_directories(catenae_tests_generators PRIVATE support fixtures)

# What the review of ergonomics added (2026-12-03): the one surface for parameters, the base a
# frame-by-frame stage names, and a stage found by a name. An image of their own, as the
# generators are: with them the battery's passed the M55's 2 MB of code at the audit level.
catenae_add_test_image(catenae_tests_surface
    SOURCES
        test_designs.cpp
        test_frequency.cpp
        test_named.cpp
        test_one_to_one.cpp)
target_include_directories(catenae_tests_surface PRIVATE support fixtures)

# The ramped biquad in every format: its float and double battery and its fixed-point one. An
# image of their own, as the analyzers are: with the fixed-point battery the battery's passed the
# M55's 2 MB of code at the audit level.
catenae_add_test_image(catenae_tests_ramped_biquad
    SOURCES
        test_ramped_biquad.cpp
        test_ramped_biquad_fixed.cpp)
# test_ramped_biquad.cpp reads the examples' low-pass table (examples/lowpass_table.h).
target_include_directories(catenae_tests_ramped_biquad PRIVATE support fixtures ../examples)

# The analyzers (C5): the contract, `tap`, the meters, the correlations, true peak and loudness.
# An image of their own, as the generators are, so that the battery's keeps room in the M55's
# 2 MB of code at the audit level.
catenae_add_test_image(catenae_tests_analyzers
    SOURCES
        test_analyzer_harness.cpp
        test_analyzer_traits.cpp
        test_correlation.cpp
        test_loudness.cpp
        test_meters.cpp
        test_ppm.cpp
        test_tap.cpp
        test_tap_reset.cpp
        test_true_peak.cpp
        test_true_peak_interpolator.cpp)
# test_loudness.cpp and test_ppm.cpp read the examples' designs (examples/loudness.h, meters.h).
target_include_directories(catenae_tests_analyzers PRIVATE support fixtures ../examples)
# A tap's reset makes no second state on the stack (CAT-TAP-007), which only Clang without
# optimization would: there this file is built so, and a frame of half its state is an error.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND NOT MSVC)
    set_source_files_properties(test_tap_reset.cpp PROPERTIES
        COMPILE_OPTIONS "-O0;-Wframe-larger-than=8192;-Werror=frame-larger-than")
endif()

# The state-variable filter (CS): its designs and the stage, with the reference its battery holds
# them against (svf_reference.h). An image of their own, as the analyzers are. The response
# kernel's battery is here too, with every recursive design's nominal latency against the kernel's
# reading of the words the design holds: the main image is near the M55's 2 MB of code.
# On the soft-float M4 it took 795 s on one runner (run 53224696946) and 1,172 on another (run
# 53228322908), where every image took about half as long again: its limit is its own.
catenae_add_test_image(catenae_tests_svf
    SOURCES
        test_response_kernel.cpp
        test_svf.cpp
        test_svf_design.cpp
        test_svf_fixed.cpp
    EMULATED_TIMEOUT 1800)
# test_svf_design.cpp reads the example's two designs (examples/filter_sweep.h).
target_include_directories(catenae_tests_svf PRIVATE support fixtures ../examples)

# A caller's own rows, of `biquad` and of `svf`: the designs and the statuses they make in every
# format, the round trip, the numbers worked out of them and the stages over them. An image of its
# own, as it holds both designers' rows entries in every format.
catenae_add_test_image(catenae_tests_rows
    SOURCES
        test_biquad_rows.cpp
        test_rows_scan.cpp
        test_svf_rows.cpp)
target_include_directories(catenae_tests_rows PRIVATE support fixtures)

# The Butterworth cuts: every order, both responses, an order in the spec beside its own type, and what
# a change of order does, in every format. An image of its own, as it holds a designer and a stage of
# every count of sections.
catenae_add_test_image(catenae_tests_cuts
    SOURCES
        test_cuts.cpp
        test_cuts_design.cpp
        test_cuts_limits.cpp)
target_include_directories(catenae_tests_cuts PRIVATE support fixtures)

# The state-variable filter's cuts, the same: one to four sections, an order in the spec beside its own
# type, a range of corners, and what a change of order does, in every format. An image of its own beside
# the Butterworth's, whose designs are in double and whose stages are the other family's.
catenae_add_test_image(catenae_tests_cuts_svf
    SOURCES
        test_cuts_svf.cpp
        test_cuts_svf_design.cpp
        test_cuts_svf_limits.cpp)
target_include_directories(catenae_tests_cuts_svf PRIVATE support fixtures)

# A design read at a frequency: its response and its group delay from the words it holds, in every
# format and both types of a reading, an FIR's from its taps and an FFT FIR's from its bins. An image
# of its own, as it holds every recursive designer and the FFT FIR's beside them.
catenae_add_test_image(catenae_tests_response
    SOURCES
        test_response.cpp
        test_response_fir.cpp
        test_response_limits.cpp)
target_include_directories(catenae_tests_response PRIVATE support)

# The state-variable filter whose cutoff is a control (D61): its design over a range, the stage
# under a control at rest and moving, and the count's promise. An image of its own: with the
# filter's battery the image passed 1,200 s under QEMU on the soft-float M4 on a slow runner.
catenae_add_test_image(catenae_tests_svf_control
    SOURCES
        test_svf_control.cpp)
# test_svf_control.cpp reads the example's filter (examples/lfo_sweep.h).
target_include_directories(catenae_tests_svf_control PRIVATE support fixtures ../examples)

# The bands (CQ): the lists of band centres and their makers, the two forms of a redesign, and the
# sections a crossover and a filter bank run, a state-variable section's nodes, the first-order
# section and each order's lists, against svf and against closed forms; and the crossover, its
# designs and the band sum. An image of its own.
catenae_add_test_image(catenae_tests_crossover
    SOURCES
        test_band_nodes.cpp
        test_bands.cpp
        test_crossover.cpp
        test_crossover_design.cpp
        test_crossover_limits.cpp
        test_crossover_ramp.cpp
        test_redesign.cpp)
# test_crossover_design.cpp reads the example's tables (examples/three_bands_tables.h).
target_include_directories(catenae_tests_crossover PRIVATE support fixtures ../examples)

# The crossover at the orders other than 4 and 8, in float and double: each side and its polarity, the
# words, the tree worked by hand, the closed form, a ramp's frames, the tails, the pins and the limits of
# an odd order. An image of its own: beside the battery of orders 4 and 8 they pass the M55's 2 MB of code.
catenae_add_test_image(catenae_tests_crossover_orders
    SOURCES
        test_crossover_orders.cpp
        test_crossover_orders_forms.cpp
        test_crossover_orders_limits.cpp)

# The crossover in Q4.27: bit for bit against a model written again from its requirements in 128 bits
# (crossover_fixed_support.h), its words, its tails and its residue, the exact sum of its bands, and
# each of its limits played on the input that is worst for it, orders 4 and 8 in one source and 12 and
# 16, with their pins, in the other. An image of its own.
catenae_add_test_image(catenae_tests_crossover_fixed
    SOURCES
        test_crossover_fixed.cpp
        test_crossover_fixed_orders.cpp)

# The filter bank (CQ): its designs by either fit, the held edge, the two sizes of design and the table a
# mailbox carries; a band against svf of the same words and against the closed form; the moving form
# against the static one; and its limits under a tone. With it the band meter over it: its levels
# against the bank's own output, its designs, its pins and its limits. An image of its own.
catenae_add_test_image(catenae_tests_filter_bank
    SOURCES
        test_band_meter.cpp
        test_band_meter_limits.cpp
        test_filter_bank.cpp
        test_filter_bank_design.cpp
        test_filter_bank_limits.cpp
        test_filter_bank_ramp.cpp)
# test_filter_bank_design.cpp reads the example's table (examples/third_octaves_tables.h) and
# test_band_meter.cpp the example's analyzer over it (examples/third_octaves.h).
target_include_directories(catenae_tests_filter_bank PRIVATE support fixtures ../examples)

# The holder of bands and the multiband (CQ): each_band against nested parallels, its waits, its
# tails, its lookups and the backings it carries; the multiband against its crossover and the sum
# alone, its refusals' controls, and the input beside one; and an FIR whose latency is below 0 through
# this holder and the others, here because the main image is near the M55's code limit. An image of its own.
catenae_add_test_image(catenae_tests_each_band
    SOURCES
        test_each_band.cpp
        test_each_band_generic.cpp
        test_fir_negative_latency.cpp
        test_multiband.cpp
        test_multiband_generic.cpp
        test_multiband_limits.cpp)
target_include_directories(catenae_tests_each_band PRIVATE support fixtures ../examples)

# The control input (CC): the control port, a stage's controls, the chain's entries that pass
# them, the holders that carry or refuse them, a generator's controls and the emit and overlay that
# carry them, a holder found by the type of what it holds, events, and the harness's checks of
# each, each failing on a fixture broken in its own way; and a stage's backing (CL), the chain's
# reset that binds it and the holders that carry it. An image of its own: the battery's is at the
# M55's 2 MB of code at the audit level.
catenae_add_test_image(catenae_tests_control
    SOURCES
        test_backing.cpp
        test_control.cpp
        test_control_harness.cpp
        test_control_holders.cpp
        test_generator_controls.cpp
        test_held_type.cpp
        test_key.cpp)
target_include_directories(catenae_tests_control PRIVATE support fixtures)

# The units' stages (D61): octaves_to_frequency and the log domain's exp2 to q31 against their
# exact values, offset, and gain and convert in Q7.24, with the chains that make a control of
# octaves. An image of its own, as the control contract's is.
catenae_add_test_image(catenae_tests_units
    SOURCES
        test_octaves_to_frequency.cpp
        test_offset.cpp
        test_units_q7_24.cpp)
target_include_directories(catenae_tests_units PRIVATE support fixtures)

# The oscillator and the phasor (D62): the shapes, the kernel against the shape's path through a
# triangle, the controls, the pins and the limits measured on their output. An image of its own,
# as the units' stages are.
catenae_add_test_image(catenae_tests_oscillator
    SOURCES
        test_oscillator.cpp
        test_oscillator_limits.cpp
        test_phasor.cpp)
target_include_directories(catenae_tests_oscillator PRIVATE support fixtures)

# The MIDI queue (D69): the queue, on the host and between two threads, which the thread
# sanitizer's leg and the arm64 leg run. An image of its own, as the oscillator's is. Each hosted
# test has 600 s: the frame clock's torn read, on a host that gives its two threads little time
# together, stamps on for up to 300 s before it fails in its own words (test_frame_clock.cpp).
catenae_add_test_image(catenae_tests_midi
    TIMEOUT 600
    SOURCES
        test_queue.cpp
        test_frame_clock.cpp
        test_midi.cpp
        test_play.cpp)
target_include_directories(catenae_tests_midi PRIVATE support fixtures ../examples)
if(Threads_FOUND)
    target_compile_definitions(catenae_tests_midi PRIVATE CATENAE_TEST_THREADS)
    target_link_libraries(catenae_tests_midi PRIVATE Threads::Threads)
endif()
# The exchange (CV): one thread's contract, its slots and its limits, an FFT FIR and a steady served;
# every interleaving of its two sides, over the code itself; and two threads, which the thread
# sanitizer's leg and the arm64 leg run. An image of its own. Each hosted test has 600 s: a side that
# is given no table fails in its own words after 240 (test_exchange_threads.cpp).
catenae_add_test_image(catenae_tests_exchange
    TIMEOUT 600
    SOURCES
        test_exchange.cpp
        test_exchange_model.cpp
        test_exchange_threads.cpp)
target_include_directories(catenae_tests_exchange PRIVATE support fixtures)
if(Threads_FOUND)
    target_compile_definitions(catenae_tests_exchange PRIVATE CATENAE_TEST_THREADS)
    target_link_libraries(catenae_tests_exchange PRIVATE Threads::Threads)
    # A state that runs on another thread than the one that names it, built only under the thread
    # sanitizer, where it passes when the sanitizer reports its data race.
    if(CMAKE_CXX_FLAGS MATCHES "-fsanitize=thread")
        add_executable(catenae_exchange_state_elsewhere exchange_state_elsewhere.cpp)
        target_include_directories(catenae_exchange_state_elsewhere PRIVATE fixtures)
        target_link_libraries(catenae_exchange_state_elsewhere PRIVATE catenae::catenae catenae::trap_handler
                                                                       catenae_test_warnings Threads::Threads)
        add_test(NAME exchange.a_state_that_runs_elsewhere_is_a_data_race COMMAND catenae_exchange_state_elsewhere)
        set_tests_properties(exchange.a_state_that_runs_elsewhere_is_a_data_race PROPERTIES
                             PASS_REGULAR_EXPRESSION "WARNING: ThreadSanitizer: data race" TIMEOUT 120)
    endif()
endif()
# On a bare-metal leg a timer interrupt is the exchange's audio side (PLAN.md 7.3).
if(CATENAE_BARE_METAL)
    target_sources(catenae_tests_exchange PRIVATE bare_metal/interrupt_exchange.cpp)
endif()

# On a bare-metal leg the board's first UART's receive interrupt is the MIDI queue's producer
# (PLAN.md 7.3): it parses, translates, stamps and pushes each byte QEMU feeds it through a
# character device, the frame clock's counter SysTick, and the main loop is the audio side. Two
# images of their own, each one GoogleTest test under the battery's one-shot main and one CTest
# test, which passes on the line the test prints followed by the main's "CATENAE_TESTS_COMPLETE
# rc=0": a queue of 128 played by `play`, and one of 4 that a slow drain fills.
if(CATENAE_BARE_METAL)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_midi_stream_dir "${CMAKE_CURRENT_BINARY_DIR}/midi_stream")
    file(MAKE_DIRECTORY "${_midi_stream_dir}")
    add_custom_command(OUTPUT "${_midi_stream_dir}/midi_stream.h" "${_midi_stream_dir}/midi_stream.bin"
                       COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/bare_metal/make_midi_stream.py"
                               "${_midi_stream_dir}"
                       DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/bare_metal/make_midi_stream.py"
                       COMMENT "The MIDI stream the UART is fed")
    list(GET CMAKE_CROSSCOMPILING_EMULATOR 0 _midi_qemu)
    list(GET CMAKE_CROSSCOMPILING_EMULATOR 2 _midi_machine)
    foreach(_uart catenae_midi_uart catenae_midi_uart_small)
        # The battery's floating_point.cpp applies the build's flush-to-zero at start-up, which the
        # voice's chain checks at the audit level.
        add_executable(${_uart} bare_metal/uart.cpp "${_midi_stream_dir}/midi_stream.h"
                                support/catenae_test/floating_point.cpp bare_metal_main.cpp)
        target_include_directories(${_uart} PRIVATE "${_midi_stream_dir}" "${CMAKE_CURRENT_SOURCE_DIR}/../examples"
                                                    "${CMAKE_CURRENT_SOURCE_DIR}/support")
        target_link_libraries(${_uart} PRIVATE catenae::catenae catenae::trap_handler GTest::gtest
                                               catenae_test_warnings catenae_contraction)
        if(_midi_machine STREQUAL "mps2-an505")
            target_compile_definitions(${_uart} PRIVATE CATENAE_MIDI_BOARD_AN505)
        elseif(_midi_machine STREQUAL "mps3-an547")
            target_compile_definitions(${_uart} PRIVATE CATENAE_MIDI_BOARD_AN547)
        endif()
        add_test(NAME ${_uart}_emulated
                 COMMAND "${_midi_qemu}" -M ${_midi_machine} -display none -monitor none -semihosting
                         -chardev "file,id=midi,path=${CMAKE_CURRENT_BINARY_DIR}/${_uart}.serial,input-path=${_midi_stream_dir}/midi_stream.bin"
                         -serial chardev:midi -kernel $<TARGET_FILE:${_uart}>)
        set_tests_properties(${_uart}_emulated PROPERTIES
            PASS_REGULAR_EXPRESSION "${_uart}: .*CATENAE_TESTS_COMPLETE rc=0 "
            FAIL_REGULAR_EXPRESSION "\\[  FAILED  \\];CATENAE_TESTS_FAULT"
            TIMEOUT 300)
    endforeach()
    target_compile_definitions(catenae_midi_uart_small PRIVATE CATENAE_MIDI_UART_SMALL)

    # The frame clock's audio side as a timer interrupt and the main loop its reader, the deployment
    # on one core in which a reader reads again. QEMU takes an interrupt only between two translation
    # blocks, and the reader's two loads that an interrupt must come between are in one, so the image
    # is run with every instruction a block of its own: without that it could not fail, which it
    # checks for itself. The option is `one-insn-per-tb` from QEMU 8.1 (8.2.2 is Ubuntu 24.04's,
    # which CI installs) and `-singlestep` before it.
    execute_process(COMMAND "${_midi_qemu}" --version OUTPUT_VARIABLE _midi_qemu_version ERROR_QUIET)
    set(_midi_one_insn -accel tcg,one-insn-per-tb=on)
    if(_midi_qemu_version MATCHES "version ([0-9]+\\.[0-9]+)" AND CMAKE_MATCH_1 VERSION_LESS 8.1)
        set(_midi_one_insn -singlestep)
    endif()
    add_executable(catenae_frame_clock_interrupt bare_metal/frame_clock_interrupt.cpp bare_metal_main.cpp)
    target_link_libraries(catenae_frame_clock_interrupt PRIVATE catenae::catenae catenae::trap_handler GTest::gtest
                                                                catenae_test_warnings catenae_contraction)
    add_test(NAME catenae_frame_clock_interrupt_emulated
             COMMAND "${_midi_qemu}" -M ${_midi_machine} ${_midi_one_insn} -nographic -semihosting
                     -kernel $<TARGET_FILE:catenae_frame_clock_interrupt>)
    set_tests_properties(catenae_frame_clock_interrupt_emulated PROPERTIES
        PASS_REGULAR_EXPRESSION "catenae_frame_clock_interrupt: .*CATENAE_TESTS_COMPLETE rc=0 "
        FAIL_REGULAR_EXPRESSION "\\[  FAILED  \\];CATENAE_TESTS_FAULT"
        TIMEOUT 300)
endif()

# The delay line (CL): its designer, each read against its definition in long double, the fade and
# a design set while one runs under any split and chunk, its backing's checks, the generic harness
# over it and its holders, and the limits its card states, each measured on its output; the line,
# and the guide's stage of its own over it (examples/freeze.h). An image of its own, as the
# oscillator's is: the main image has passed the M55's 2 MB of code once.
catenae_add_test_image(catenae_tests_delay_line
    SOURCES
        test_delay_line.cpp
        test_delay_line_fixed.cpp
        test_delay_line_limits.cpp
        test_line.cpp
        ../examples/freeze_battery.cpp)
target_include_directories(catenae_tests_delay_line PRIVATE support fixtures ../examples)

# The frequency shifter: the shift, its image and its pair's band, the oscillator's phase and
# magnitude, the bypass at 0 and a design set between calls, against the pair's own response. An
# image of its own, as the other stages' since the battery passed the M55's 2 MB of code.
catenae_add_test_image(catenae_tests_frequency_shifter
    SOURCES
        test_frequency_shifter.cpp)
target_include_directories(catenae_tests_frequency_shifter PRIVATE support fixtures)


# The feedback delay (CD): its contract, the DC blocker its loop takes by default, its limits, and
# TapTools' delay as a model in double, and its fixed point bit for bit against a model written again
# from the requirements. An image of its own, as the delay line's is. Three tests need more than a
# bare-metal board holds or its emulator runs in time: a glide of 2^24 frames, a float line past 2^24
# frames, 64 MiB, and 150 lines run until they rest.
catenae_add_test_image(catenae_tests_feedback_delay
    SOURCES
        test_dc_blocker.cpp
        test_feedback_delay.cpp
        test_feedback_delay_fixed.cpp
        test_feedback_delay_limits.cpp
    MAIN_FILTER
        "*-*.AGlideOfTwoToThe24FramesEnds:feedback_delay.AFloatControlPastTwoToThe24ReadsInsideItsLine:feedback_delay_fixed_limits.TheLineComesToRestAfterItsInputStops")
target_include_directories(catenae_tests_feedback_delay PRIVATE support fixtures)


# The multitap (CH): its designer, each tap at rest against the delay line, a gliding tap against
# the feedback delay, the two orders against each other and against a read with no ring, the hold, its
# tail, the generic harness over it and its holders, its fixed point against the stage written again
# from its requirements, and the limits its card states. An image of its own, as the delay line's is.
# One test runs a glide of 5.7 million frames a frame at a time, more than an emulator runs in time.
catenae_add_test_image(catenae_tests_multitap
    SOURCES
        test_multitap.cpp
        test_multitap_fixed.cpp
        test_multitap_limits.cpp
    MAIN_FILTER
        "*-multitap.ThePointsWordIsHeld")
target_include_directories(catenae_tests_multitap PRIVATE support fixtures)


# The FFT at the lengths 2^k times 3, 5 or 15 (CM): their transforms, bits, tables and limit, the
# windows at those lengths with every window's pins, and the STFT at the segments 960, 480, 320
# and 1920. An image of its own: catenae_tests has passed the M55's 2 MB of code three times. Its
# lengths end where the battery's do: 2^20 hosted, 65536 under Hexagon's emulator, and on a
# bare-metal leg 960 in both formats and 1920 in float, whose frames, tables and windows its RAM
# and flash hold.
catenae_add_test_image(catenae_tests_fft_lengths
    SOURCES
        test_fft_lengths.cpp
        test_stft_lengths.cpp
        test_window_lengths.cpp)
target_include_directories(catenae_tests_fft_lengths PRIVATE support fixtures)
if(CATENAE_BARE_METAL)
    target_compile_definitions(catenae_tests_fft_lengths PRIVATE CATENAE_TEST_MAX_FFT_N=4096)
elseif(CMAKE_CROSSCOMPILING)
    target_compile_definitions(catenae_tests_fft_lengths PRIVATE CATENAE_TEST_MAX_FFT_N=65536)
endif()

# The recursive converters (C7's third part): the half-bands, their cascades and the guard band
# filter, their contracts and their references. An image of their own, as the references are.
catenae_add_test_image(catenae_tests_iir
    SOURCES
        test_guard_band.cpp
        test_guard_band_reference.cpp
        test_iir_chain_reference_balanced.cpp
        test_iir_chain_reference_economy.cpp
        test_iir_chain_reference_super_economy.cpp
        test_iir_chain_reference_transparent.cpp
        test_iir_halfband.cpp
        test_iir_reference_near_linear.cpp
        test_iir_reference_nonlinear.cpp
        test_iir_scipy.cpp
        test_iir_tables.cpp)
target_include_directories(catenae_tests_iir PRIVATE support fixtures)

# What the recursive converters do with a signal, measured on their own output: the stopbands,
# aliases and images, the round trip, full-scale drives in the fixed formats and non-finite input
# (SampleRateTap's own tests of them, carried). An image of its own, beside the references.
catenae_add_test_image(catenae_tests_iir_quality
    SOURCES
        test_guard_band_limits.cpp
        test_guard_band_quality.cpp
        test_guard_band_saturation.cpp
        test_iir_composition.cpp
        test_iir_flush_to_zero.cpp
        test_iir_non_finite.cpp
        test_iir_quality.cpp
        test_iir_saturation.cpp)
target_include_directories(catenae_tests_iir_quality PRIVATE support fixtures)

# CT: the recursive stage by 3, its contract, its pins and its references, and what it does with
# a signal. An image of its own, as the half-band's are, for the M55's code and ITCM.
catenae_add_test_image(catenae_tests_iir_thirdband
    SOURCES
        test_iir_thirdband.cpp
        test_iir_thirdband_flush_to_zero.cpp
        test_iir_thirdband_non_finite.cpp
        test_iir_thirdband_quality.cpp
        test_iir_thirdband_reference.cpp
        test_iir_thirdband_saturation.cpp
        test_iir_thirdband_scipy.cpp)
target_include_directories(catenae_tests_iir_thirdband PRIVATE support fixtures)

# CT: the recursive cascades with a stage by 3 (iir_cascade.h): the chains they are, the 48 by 6,
# 12 and 24 against their pins in five formats, and what folds onto a passband. An image of its
# own, as the stage's is, for the M55's code and ITCM.
catenae_add_test_image(catenae_tests_iir_cascade
    SOURCES
        test_iir_cascade.cpp
        test_iir_cascade_reference_balanced.cpp
        test_iir_cascade_reference_economy.cpp
        test_iir_cascade_reference_super_economy.cpp
        test_iir_cascade_reference_transparent.cpp)
target_include_directories(catenae_tests_iir_cascade PRIVATE support fixtures)

# bridge (C7's fourth part): the stage, its contracts and its references, and the coverage
# matrix's chains through it. Two images of their own, as the references are: the 360 chains in
# five formats are 1.7 MB of the M55's code alone, so the chains at balanced and transparent run
# in the second.
catenae_add_test_image(catenae_tests_bridge
    SOURCES
        test_bridge.cpp
        test_bridge_chain_reference_economy.cpp
        test_bridge_chain_reference_super_economy.cpp
        test_bridge_cross_validation.cpp
        test_bridge_design.cpp
        test_bridge_matrix.cpp
        test_bridge_matrix_quality_balanced.cpp
        test_bridge_matrix_quality_economy.cpp
        test_bridge_matrix_quality_super_economy.cpp
        test_bridge_matrix_quality_transparent.cpp
        test_bridge_non_finite.cpp
        test_bridge_quality.cpp
        test_bridge_reference.cpp
        test_bridge_saturation.cpp
        test_bridge_scipy.cpp)
target_include_directories(catenae_tests_bridge PRIVATE support fixtures)
catenae_add_test_image(catenae_tests_bridge_chains
    SOURCES
        test_bridge_chain_reference_balanced.cpp
        test_bridge_chain_reference_transparent.cpp)
target_include_directories(catenae_tests_bridge_chains PRIVATE support fixtures)

# The asynchronous converter (C8): its banks and resampler against their pins, in images of
# their own, on every leg as the battery is. The two large banks' tables (1 MB in four formats)
# are an image apart from the two small ones', so that each fits the M55's 2 MB of code.
catenae_add_test_image(catenae_tests_async
    SOURCES
        test_async.cpp
        test_async_balanced.cpp
        test_async_bank.cpp
        test_async_fast.cpp
        test_async_resampler.cpp
        test_async_threads.cpp)
target_include_directories(catenae_tests_async PRIVATE support fixtures)
if(Threads_FOUND)
    target_compile_definitions(catenae_tests_async PRIVATE CATENAE_TEST_THREADS)
    target_link_libraries(catenae_tests_async PRIVATE Threads::Threads)
endif()
# On a bare-metal leg a timer interrupt is the converter's producer (PLAN.md 7.3).
if(CATENAE_BARE_METAL)
    target_sources(catenae_tests_async PRIVATE bare_metal/interrupt_async.cpp)
endif()
catenae_add_test_image(catenae_tests_async_banks
    SOURCES
        test_async_program.cpp
        test_async_transparent.cpp)
target_include_directories(catenae_tests_async_banks PRIVATE support fixtures)
# The converter measured on its own output (the audit of 2026-12-01, findings 15 and 16): tones
# across the band, a program-weighted comb, its banks' responses, a drifting clock, slips, full
# scale and non-finite input. An image apart: the hosted legs link all four banks into it, and
# the emulated ones, where the long runs are compiled out, only the two small ones.
catenae_add_test_image(catenae_tests_async_quality
    SOURCES
        test_async_bank_response.cpp
        test_async_channels.cpp
        test_async_lifecycle.cpp
        test_async_non_finite.cpp
        test_async_saturation.cpp
        test_async_tones.cpp
        test_async_tracking.cpp)
target_include_directories(catenae_tests_async_quality PRIVATE support fixtures)

# Every stage a template on its sample format, its contract (not its arithmetic) instantiated
# for q31 (D47): an object built on every leg.
add_library(catenae_q31_traits OBJECT q31_traits.cpp)
target_link_libraries(catenae_q31_traits PRIVATE catenae::catenae catenae_test_warnings)

# The table generator (tools/tablegen, PLAN.md 3.3, 12): a host tool, built and checked where its
# designs were printed, on a Linux host with glibc, at contraction off as the battery is: the
# committed tables must be what it writes. Another libm may round the sine otherwise.
if(NOT CMAKE_CROSSCOMPILING AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
    add_executable(catenae_tablegen "${PROJECT_SOURCE_DIR}/tools/tablegen/nyquist_tables.cpp")
    # The pins are the library's (catenae/detail/rational_pins.h): the generator reads its headers.
    target_link_libraries(catenae_tablegen PRIVATE catenae::catenae catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.TablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen>
                     "-DLIBRARY=${PROJECT_SOURCE_DIR}/include/catenae/nyquist_tables.h"
                     "-DTESTS=${CMAKE_CURRENT_SOURCE_DIR}/support/catenae_test/nyquist_test_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check.cmake")
    # The FFT FIR's example tables: the library's own from_spec(), so the generator links the core.
    add_executable(catenae_tablegen_fft_fir "${PROJECT_SOURCE_DIR}/tools/tablegen/fft_fir_tables.cpp")
    target_link_libraries(catenae_tablegen_fft_fir PRIVATE catenae::catenae catenae::trap_handler
                                                           catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.FftFirTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_fft_fir>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/examples/fft_fir_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_fft_fir.cmake")
    # The integer log domain's polynomials: long double arithmetic alone, so the generator links
    # nothing of the library's.
    add_executable(catenae_tablegen_log_domain "${PROJECT_SOURCE_DIR}/tools/tablegen/log_domain_tables.cpp")
    target_link_libraries(catenae_tablegen_log_domain PRIVATE catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.LogDomainTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_log_domain>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/include/catenae/detail/log_domain_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_log_domain.cmake")
    # The recursive designs: DspTap's closed forms over its libm-free math (carried) and its
    # committed rows, and the third-bands' designer over the same math (D57), which is most of
    # the generator's run; beside them the numbers glibc computes (the delays, the windows, the
    # tails), the Chebyshev II's practical tail by the library's own search
    # (catenae/detail/recursive_tail.h).
    add_executable(catenae_tablegen_iir "${PROJECT_SOURCE_DIR}/tools/tablegen/iir_tables.cpp")
    target_link_libraries(catenae_tablegen_iir PRIVATE catenae::catenae catenae_test_warnings catenae_contraction)
    # Its delays and deviations are glibc's x86-64 libm's last bits, where the header was written, so
    # the whole header is compared there. On another processor the comparison is of the nonlinear
    # third-bands less their deviations: the designer's own numbers, which use no libm and are to be
    # the same bits on every host (measured so on AArch64; docs/sketches/third-band/findings.md, B30).
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    add_test(NAME tablegen.IirTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_iir>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/include/catenae/iir_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_iir.cmake")
    else()
    add_test(NAME tablegen.IirThirdbandDesignsAreTheDesignersOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_iir>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/include/catenae/iir_tables.h" -DDESIGNER_ONLY=ON
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_iir.cmake")
    endif()
    # bridge's designs: SampleRateTap's prototype over DspTap's Kaiser designer, glibc's sine as
    # the Nyquist designs'; the profiles' numbers are the library's (catenae/detail/bridge_pins.h).
    add_executable(catenae_tablegen_bridge "${PROJECT_SOURCE_DIR}/tools/tablegen/bridge_tables.cpp")
    target_link_libraries(catenae_tablegen_bridge PRIVATE catenae::catenae catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.BridgeTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_bridge>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/include/catenae/bridge_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_bridge.cmake")
    # The asynchronous converter's banks (C8): the library's own from_spec(), so the generator links the core.
    add_executable(catenae_tablegen_async_banks "${PROJECT_SOURCE_DIR}/tools/tablegen/async_bank_tables.cpp")
    target_link_libraries(catenae_tablegen_async_banks PRIVATE catenae::catenae catenae::trap_handler
                                                               catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.AsyncBanksAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_async_banks>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/src"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_async_banks.cmake")
    # The controls' tables: committed rows a Python generator writes in mpmath
    # (tools/reference/make_control_tables.py), carried into the header and printed exactly, so the
    # generator computes nothing and the header is compared on every hosted Linux leg.
    add_executable(catenae_tablegen_control "${PROJECT_SOURCE_DIR}/tools/tablegen/control_tables.cpp")
    target_link_libraries(catenae_tablegen_control PRIVATE catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.ControlTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_control>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/include/catenae/detail/control_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_control.cmake")
    # The feedback delay's equal-power mix: committed rows a Python generator fits in mpmath
    # (tools/reference/make_feedback_delay_rows.py), carried into the header and printed exactly.
    add_executable(catenae_tablegen_feedback_delay "${PROJECT_SOURCE_DIR}/tools/tablegen/feedback_delay_tables.cpp")
    target_link_libraries(catenae_tablegen_feedback_delay PRIVATE catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.FeedbackDelayTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_feedback_delay>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/include/catenae/detail/feedback_delay_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}"
                     -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_feedback_delay.cmake")
    # The three-band crossover's table: each g by the generator's own tangent, which calls no libm,
    # and the numbers the library's designer reports of those words. And the third-octave bank's: the
    # double designer's words rounded to float, and the float one's tails raised to a round number. So
    # the generator links the core, and each header is compared whole on every hosted Linux leg.
    add_executable(catenae_tablegen_bands "${PROJECT_SOURCE_DIR}/tools/tablegen/band_tables.cpp")
    target_link_libraries(catenae_tablegen_bands PRIVATE catenae::catenae catenae::trap_handler
                                                         catenae_test_warnings catenae_contraction)
    add_test(NAME tablegen.ThreeBandsTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_bands>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/examples/three_bands_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_bands.cmake")
    add_test(NAME tablegen.ThirdOctavesTablesAreTheGeneratorsOutput
             COMMAND "${CMAKE_COMMAND}" -DGENERATOR=$<TARGET_FILE:catenae_tablegen_bands>
                     "-DCOMMITTED=${PROJECT_SOURCE_DIR}/examples/third_octaves_tables.h"
                     "-DWORK=${CMAKE_CURRENT_BINARY_DIR}" -P "${PROJECT_SOURCE_DIR}/tools/tablegen/check_bands.cmake")

    # The wide run behind a floating biquad design's residue (tools/residue): the stage itself under
    # flush-to-zero over many designs, against the bound made from the rows each holds. CTest runs
    # a sample of it; the run the requirement quotes is the same program with more designs:
    #   catenae_biquad_residue --designs 10000 --seed 1     (and --seed 2)
    #   catenae_biquad_residue --designs 0 --cuts 10000 --seed 1
    add_executable(catenae_biquad_residue "${PROJECT_SOURCE_DIR}/tools/residue/biquad_residue.cpp")
    target_link_libraries(catenae_biquad_residue PRIVATE catenae::catenae catenae::trap_handler catenae::test_support
                                                         catenae_test_warnings catenae_contraction)
    add_test(NAME residue.NoDesignOfASampleKeepsMoreThanItsBound
             COMMAND catenae_biquad_residue --designs 150 --seed 7 --literal 100000 --settle 100000 --watch 200000)
    add_test(NAME residue.NoCutOfASampleKeepsMoreThanItsBound
             COMMAND catenae_biquad_residue --designs 0 --cuts 150 --seed 7 --literal 100000 --settle 100000 --watch
                     200000)

    # Every bit of the designs a tree makes (tools/cuts): one line a design, for a change that means to
    # move none of them to be compared with the tree before it. No test runs it; it is built so that it
    # goes on compiling.
    add_executable(catenae_design_bits "${PROJECT_SOURCE_DIR}/tools/cuts/design_bits.cpp")
    target_link_libraries(catenae_design_bits PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings
                                                      catenae_contraction)
    foreach(_tool IN ITEMS svf_design_bits svf_last_bit svf_distance)
        add_executable(catenae_${_tool} "${PROJECT_SOURCE_DIR}/tools/cuts/${_tool}.cpp")
        target_include_directories(catenae_${_tool} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
        target_link_libraries(catenae_${_tool} PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings
                                                       catenae_contraction)
    endforeach()

    # The wide run behind how near a cut's words are to its formula (tools/cuts), which the battery
    # samples (catenae_tests_cuts). What the requirements quote is:
    #   catenae_cut_distance 50000 1     (and 50000 2)
    add_executable(catenae_cut_distance "${PROJECT_SOURCE_DIR}/tools/cuts/design_distance.cpp")
    target_include_directories(catenae_cut_distance PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(catenae_cut_distance PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings
                                                       catenae_contraction)

    # The wide runs behind a caller's own rows (tools/rows): the band's floor, the rows' scan beside
    # a dense search, what the guard lets through, and the round trip, which CTest samples. What the
    # requirements quote is the same program with its other words and more designs:
    #   catenae_rows_survey floor;  catenae_rows_survey cascades 100000 2;  sections 50000 1;
    #   guard 200000 2;  trip 20000 1;  near 2000 1;  between 100000 1;  joints 300000 1;  tails 100000 1
    add_executable(catenae_rows_survey "${PROJECT_SOURCE_DIR}/tools/rows/rows_survey.cpp")
    target_include_directories(catenae_rows_survey PRIVATE "${PROJECT_SOURCE_DIR}/src")
    target_link_libraries(catenae_rows_survey PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings
                                                      catenae_contraction)
    add_test(NAME rows.ASampleOfSpecsComesBackFromItsRows COMMAND catenae_rows_survey trip 300 3)
endif()

# What must not compile (tests/compile_fail) and what must and must not link (tests/link).
add_subdirectory(compile_fail)
add_subdirectory(link)

# A library built on catenae, as anyone's would be (tests/consumer): a project of its own
# that adds this checkout as a subdirectory and tests itself with the test support. CTest
# configures it, builds it and runs its tests, with this build's toolchain and choices and the
# GoogleTest this build fetched. Coverage and the realtime sanitizer are not passed on: their
# options instrument catenae's own directory alone, so the outside image would link sanitized
# objects without the sanitizer's runtime.
set(_catenae_consumer_options "-DCATENAE_ROOT=${PROJECT_SOURCE_DIR}")
if(googletest_SOURCE_DIR)
    list(APPEND _catenae_consumer_options "-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=${googletest_SOURCE_DIR}")
endif()
foreach(_var IN ITEMS CMAKE_TOOLCHAIN_FILE CMAKE_BUILD_TYPE CMAKE_C_COMPILER CMAKE_CXX_COMPILER CMAKE_CXX_FLAGS
                      CMAKE_EXE_LINKER_FLAGS CMAKE_CXX_COMPILER_LAUNCHER CATENAE_CXX_STANDARD CATENAE_CHECKS
                      CATENAE_FLUSH_TO_ZERO CATENAE_FFT_F32 CATENAE_FFT_F64 CATENAE_FFT_Q15 CATENAE_FFT_Q31
                      CATENAE_CMSIS_DSP_SOURCE CATENAE_CMSIS_CORE CATENAE_M4_FPU CATENAE_AMALGAMATION HELIUM
                      FASTBUILD HEXAGON_TOOLCHAIN_ROOT)
    if(DEFINED CACHE{${_var}} AND NOT "$CACHE{${_var}}" STREQUAL "")
        list(APPEND _catenae_consumer_options "-D${_var}=$CACHE{${_var}}")
    endif()
endforeach()
set(_catenae_consumer_generator --build-generator "${CMAKE_GENERATOR}")
if(CMAKE_GENERATOR_PLATFORM)
    list(APPEND _catenae_consumer_generator --build-generator-platform "${CMAKE_GENERATOR_PLATFORM}")
endif()
if(CMAKE_GENERATOR_TOOLSET)
    list(APPEND _catenae_consumer_generator --build-generator-toolset "${CMAKE_GENERATOR_TOOLSET}")
endif()
if(CMAKE_MAKE_PROGRAM)
    list(APPEND _catenae_consumer_generator --build-makeprogram "${CMAKE_MAKE_PROGRAM}")
endif()
add_test(NAME consumer.BuildsAndPassesItsTests
         COMMAND "${CMAKE_CTEST_COMMAND}" --build-and-test "${CMAKE_CURRENT_SOURCE_DIR}/consumer"
                 "${CMAKE_CURRENT_BINARY_DIR}/consumer" ${_catenae_consumer_generator} --build-config $<CONFIG>
                 --build-options ${_catenae_consumer_options}
                 --test-command "${CMAKE_CTEST_COMMAND}" --output-on-failure -C $<CONFIG>)
set_tests_properties(consumer.BuildsAndPassesItsTests PROPERTIES
    LABELS consumer TIMEOUT 2400 PROCESSORS 4 ENVIRONMENT "CMAKE_BUILD_PARALLEL_LEVEL=4")

# Getting started's programs (tutorial/), a project of their own as a reader's is: CTest builds them
# with this build's toolchain and choices, under catenae's warnings as errors, and runs each step
# that writes a file and the check that step 3's callbacks write step 2's file, bit for bit; on a
# Cortex-M board step 1 alone, the others asking for more memory than it has. It runs a program
# that breaks a rule too, and reads the failed check's code from what the tutorial's handler
# prints. The step that opens a sound card is left out here: ci.yml compiles it on a push to main.
set(_catenae_tutorial_options ${_catenae_consumer_options})
list(FILTER _catenae_tutorial_options EXCLUDE REGEX "^-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=")
list(APPEND _catenae_tutorial_options -DTUTORIAL_LIVE=OFF -DTUTORIAL_CHECKED=ON)
add_test(NAME tutorial.BuildsAndSoundsTheSame
         COMMAND "${CMAKE_CTEST_COMMAND}" --build-and-test "${PROJECT_SOURCE_DIR}/tutorial"
                 "${CMAKE_CURRENT_BINARY_DIR}/tutorial" ${_catenae_consumer_generator} --build-config $<CONFIG>
                 --build-options ${_catenae_tutorial_options}
                 --test-command "${CMAKE_CTEST_COMMAND}" --output-on-failure -C $<CONFIG>)
set_tests_properties(tutorial.BuildsAndSoundsTheSame PROPERTIES
    LABELS tutorial TIMEOUT 2400 PROCESSORS 4 ENVIRONMENT "CMAKE_BUILD_PARALLEL_LEVEL=4")

# The README's quick start is compiled (PLAN.md section 11.2, rule 7): its first ```cpp block,
# under the test warning set, on every leg.
file(READ "${PROJECT_SOURCE_DIR}/README.md" _catenae_readme)
string(REGEX MATCH "```cpp\n([^`]*)```" _catenae_quick_start "${_catenae_readme}")
if(NOT CMAKE_MATCH_1)
    message(FATAL_ERROR "README.md has no ```cpp quick start")
endif()
file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/readme_quick_start.cpp"
     CONTENT "// Generated from README.md's quick start by tests/CMakeLists.txt.\n${CMAKE_MATCH_1}")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/README.md")
add_library(catenae_readme_quick_start OBJECT "${CMAKE_CURRENT_BINARY_DIR}/readme_quick_start.cpp")
target_link_libraries(catenae_readme_quick_start PRIVATE catenae::catenae catenae_test_warnings)


# Every hosted battery image, built by one target, catenae_test_images, and listed one path to a
# line in catenae_test_images.txt: the site's requirement pages report the results of the tests
# that cite them, whichever image holds them (scripts/build_site.sh, the docs job).
get_property(_images GLOBAL PROPERTY CATENAE_TEST_IMAGES)
if(_images)
    add_custom_target(catenae_test_images)
    add_dependencies(catenae_test_images ${_images})
    set(_paths "")
    foreach(_image IN LISTS _images)
        string(APPEND _paths "$<TARGET_FILE:${_image}>\n")
    endforeach()
    get_property(_multi_config GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
    if(_multi_config)
        file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/$<CONFIG>/catenae_test_images.txt" CONTENT "${_paths}")
    else()
        file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/catenae_test_images.txt" CONTENT "${_paths}")
    endif()
endif()
