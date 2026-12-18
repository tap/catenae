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
        test_dynamics.cpp
        test_dynamics_design.cpp
        test_dynamics_fixed.cpp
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
        # examples/ring_modulator.h) and the spectral gate of PLAN.md 9.5 (examples/spectral_gate.h):
        # their batteries run with this one.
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
        test_tone.cpp)
target_include_directories(catenae_tests_generators PRIVATE support fixtures)

# What the review of ergonomics added (2026-12-03): the one surface for parameters, the base a
# frame-by-frame stage names, and a stage found by a name. An image of their own, as the
# generators are: with them the battery's passed the M55's 2 MB of code at the audit level.
catenae_add_test_image(catenae_tests_surface
    SOURCES
        test_designs.cpp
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
        test_analyzer_traits.cpp
        test_correlation.cpp
        test_loudness.cpp
        test_meters.cpp
        test_ppm.cpp
        test_tap.cpp
        test_true_peak.cpp)
# test_loudness.cpp and test_ppm.cpp read the examples' designs (examples/loudness.h, meters.h).
target_include_directories(catenae_tests_analyzers PRIVATE support fixtures ../examples)

# The state-variable filter (CS): its designs and the stage, with the reference its battery holds
# them against (svf_reference.h). An image of their own, as the analyzers are.
catenae_add_test_image(catenae_tests_svf
    SOURCES
        test_svf.cpp
        test_svf_design.cpp
        test_svf_fixed.cpp)
# test_svf_design.cpp reads the example's two designs (examples/filter_sweep.h).
target_include_directories(catenae_tests_svf PRIVATE support fixtures ../examples)

# The state-variable filter whose cutoff is a control (D61): its design over a range, the stage
# under a control at rest and moving, and the count's promise. An image of its own: with the
# filter's battery the image passed 1,200 s under QEMU on the soft-float M4 on a slow runner.
catenae_add_test_image(catenae_tests_svf_control
    SOURCES
        test_svf_control.cpp)
# test_svf_control.cpp reads the example's filter (examples/lfo_sweep.h).
target_include_directories(catenae_tests_svf_control PRIVATE support fixtures ../examples)

# The control input (CC): the control port, a stage's controls, the chain's entries that pass
# them, the holders that carry or refuse them, a generator's controls and the emit and overlay that
# carry them, events, and the harness's checks of each, each failing on a fixture broken in its own
# way; and a stage's backing (CL), the chain's reset that binds it and the holders that carry it. An
# image of its own: the battery's is at the M55's 2 MB of code at the audit level.
catenae_add_test_image(catenae_tests_control
    SOURCES
        test_backing.cpp
        test_control.cpp
        test_control_harness.cpp
        test_control_holders.cpp
        test_generator_controls.cpp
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
# sanitizer's leg and the arm64 leg run. An image of its own, as the oscillator's is.
catenae_add_test_image(catenae_tests_midi
    SOURCES
        test_queue.cpp
        test_frame_clock.cpp
        test_midi.cpp)
target_include_directories(catenae_tests_midi PRIVATE support fixtures)
if(Threads_FOUND)
    target_compile_definitions(catenae_tests_midi PRIVATE CATENAE_TEST_THREADS)
    target_link_libraries(catenae_tests_midi PRIVATE Threads::Threads)
endif()
# On a bare-metal leg the board's first UART's receive interrupt is the MIDI queue's producer
# (PLAN.md 7.3): it parses, translates, stamps and pushes each byte QEMU feeds it through a
# character device, and the main loop drains the queue. Two images of their own, each one CTest
# test judged on the line it prints: a queue of 128, and one of 4 that a slow drain fills.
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
        add_executable(${_uart} bare_metal/uart.cpp "${_midi_stream_dir}/midi_stream.h")
        target_include_directories(${_uart} PRIVATE "${_midi_stream_dir}")
        target_link_libraries(${_uart} PRIVATE catenae::catenae catenae::trap_handler catenae_test_warnings
                                               catenae_contraction)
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
            PASS_REGULAR_EXPRESSION "${_uart}: .* overruns: ok"
            FAIL_REGULAR_EXPRESSION "FAIL;CATENAE_TESTS_FAULT"
            TIMEOUT 300)
    endforeach()
    target_compile_definitions(catenae_midi_uart_small PRIVATE CATENAE_MIDI_UART_SMALL)
endif()

# The delay line (CL): its designer, each read against its definition in long double, the fade and
# a design set while one runs under any split and chunk, its backing's checks, the generic harness
# over it and its holders, and the limits its card states, each measured on its output. An image
# of its own, as the oscillator's is.
catenae_add_test_image(catenae_tests_delay_line
    SOURCES
        test_delay_line.cpp
        test_delay_line_fixed.cpp
        test_delay_line_limits.cpp)
target_include_directories(catenae_tests_delay_line PRIVATE support fixtures)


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

# agc, the leveler: its equations, its design and its limits. An image of its own: catenae_tests
# passed the M55's 2 MB of code at the audit level by 900 bytes.
catenae_add_test_image(catenae_tests_agc
    SOURCES
        test_agc.cpp
        test_agc_design.cpp
        test_agc_fixed.cpp)
target_include_directories(catenae_tests_agc PRIVATE support fixtures ../examples)

# The canceller: its stage, MuTap's lines, its bare core, its latch and rescues, and its design,
# over the cancellers' harness (support/cancellers) and rooms (fixtures/rooms). An image of its
# own, as each stage's since the M55's 2 MB of code was passed. Its limit under an emulator is
# 1,800 s: the M55 ran it in 803 to 891 s (run 49677514739) and 778 s (job 153648156924), and a
# runner that ran its tests 1.57 times as long timed it out at 1,200 with 1,183 s done over 161 of
# them (job 153618835478).
catenae_add_test_image(catenae_tests_canceller
    EMULATED_TIMEOUT 1800
    SOURCES
        test_canceller.cpp
        test_canceller_adaptation_loop.cpp
        test_canceller_closed_loop.cpp
        test_canceller_coupled.cpp
        test_canceller_design.cpp
        test_canceller_echo.cpp
        test_canceller_kalman_loop.cpp
        test_canceller_nlms.cpp
        test_canceller_pem.cpp
        test_canceller_preset.cpp
        test_canceller_prewhitening.cpp
        test_canceller_references.cpp
        test_canceller_rooms.cpp
        test_half_wave_decorrelator.cpp
        test_prewhitening.cpp)
target_include_directories(catenae_tests_canceller PRIVATE support fixtures)

# The loop and its guard: feedback_loop, the howl guard, the howl detector beside MuTap's carried into
# the battery (support/cancellers/howl_detector.h), the guarded canceller's statistics, the plate the
# battery writes from Dattorro's paper, the frequency shifter, a shift in the loop and several feeds. An
# image of its own.
catenae_add_test_image(catenae_tests_feedback
    SOURCES
        test_canceller_decorrelation.cpp
        test_feedback_example.cpp
        test_feedback_feeds.cpp
        test_feedback_loop.cpp
        test_feedback_pauses.cpp
        test_frequency_shifter.cpp
        test_howl_detector.cpp
        test_howl_guard.cpp
        test_howl_guard_loop.cpp
        test_howl_guard_statistics.cpp
        test_reverb_plate.cpp)
target_include_directories(catenae_tests_feedback PRIVATE support fixtures ../examples)

# The residual suppressor behind the canceller: its stage, its design, MuTap's two lines and its
# guard. An image of its own.
catenae_add_test_image(catenae_tests_suppressor
    SOURCES
        test_echo_example.cpp
        test_g168.cpp
        test_itu_doubletalk.cpp
        test_itu_dynamics.cpp
        test_itu_echo.cpp
        test_itu_float.cpp
        test_itu_signals.cpp
        test_residual_suppressor.cpp
        test_residual_suppressor_design.cpp
        test_suppressor_chain.cpp)
target_include_directories(catenae_tests_suppressor PRIVATE support fixtures ../examples)

# The cancellers' claims (CATENAE_BUILD_CLAIMS, the claims job alone): each a median over seed sets,
# or an ITU or G.168 row at 48 and 16 kHz, built from the same sources as the canaries with
# CATENAE_TEST_CLAIMS defined. The feedback claims are the closed loop's, the echo claims the open
# loop's and the suppressor's chain's.
if(CATENAE_BUILD_CLAIMS)
    catenae_add_test_image(catenae_tests_feedback_claims
        SOURCES
            test_canceller_adaptation_loop.cpp
            test_canceller_closed_loop.cpp
            test_canceller_decorrelation.cpp
            test_canceller_kalman_loop.cpp
            test_canceller_pem.cpp
            test_canceller_rooms.cpp
            test_feedback_feeds.cpp
            test_feedback_loop.cpp
            test_howl_guard_loop.cpp
            test_howl_guard_statistics.cpp
            test_reverb_plate.cpp
        LABELS claims
        TIMEOUT 900
        TEST_PREFIX claims.
        NOT_ON_SITE)
    target_include_directories(catenae_tests_feedback_claims PRIVATE support fixtures)
    target_compile_definitions(catenae_tests_feedback_claims PRIVATE CATENAE_TEST_CLAIMS=1)
    # The plate's, the shift's and the feeds' claims run their seed sets on up to four threads.
    if(Threads_FOUND)
        target_link_libraries(catenae_tests_feedback_claims PRIVATE Threads::Threads)
    endif()
    catenae_add_test_image(catenae_tests_echo_claims
        SOURCES
            test_canceller_echo.cpp
            test_canceller_preset.cpp
            test_g168.cpp
            test_itu_doubletalk.cpp
            test_itu_dynamics.cpp
            test_itu_echo.cpp
        LABELS claims
        TIMEOUT 900
        TEST_PREFIX claims.
        NOT_ON_SITE)
    target_include_directories(catenae_tests_echo_claims PRIVATE support fixtures)
    target_compile_definitions(catenae_tests_echo_claims PRIVATE CATENAE_TEST_CLAIMS=1)
endif()

# What a dynamics stage takes its level of (D65's detector): the detect forms in compressor,
# expander and agc. An image of its own, as the leveler's is.
catenae_add_test_image(catenae_tests_detect
    SOURCES
        test_detect.cpp
        test_keyed_dynamics.cpp)
target_include_directories(catenae_tests_detect PRIVATE support fixtures ../examples)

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
endif()

# What must not compile (tests/compile_fail) and what must and must not link (tests/link).
add_subdirectory(compile_fail)
add_subdirectory(link)

# A library written on catenae, as one outside it would be (tests/consumer): a project of its own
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
