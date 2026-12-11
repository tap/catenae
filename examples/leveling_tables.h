/// @file leveling_tables.h
/// @brief The leveling example's designs as tables in ROM, each beside the spec it was made from:
/// a microphone's leveler and the high-pass ahead of it, in float and in Q4.27, and a programme's
/// (guide: Leveling).
//
// Copyright 2026 Timothy Place
//
// The numbers were printed, the float ones in hexadecimal so that every bit is written and the
// Q4.27 ones as integers, by from_spec() on the hosted Linux leg's build (GCC 13, glibc's log, exp,
// expm1, tan and sin), from the specs beside them; the battery checks each table against from_spec()
// of its spec on every leg (test_agc_design.cpp, TheExampleTablesAreWhatMakeGives). Nothing here
// runs a designer: an image of these tables links no software double. The times are in frames: at
// 48 kHz, 48 frames is 1 ms.

#ifndef CATENAE_EXAMPLES_LEVELING_TABLES_H
#define CATENAE_EXAMPLES_LEVELING_TABLES_H


#include "catenae/agc_design.h"
#include "catenae/biquad_design.h"
#include "catenae/dynamics_design.h"

namespace example {

    // ANCHOR: microphone
    /// A microphone at 48 kHz: toward -20 dB, raised by 24 dB at most and lowered by 12, the gain
    /// moving only while the level is at or above -50 dB. The level is a mean over 9600 frames
    /// (200 ms) and the gate's envelope one over 480 (10 ms); the gain falls with a time of 12000
    /// frames (250 ms) and rises with one of 150000 (3.125 s).
    inline constexpr catenae::agc_spec microphone_spec = catenae::agc_spec{}
                                                             .with_target_db(-20.0)
                                                             .with_max_gain_db(24.0)
                                                             .with_min_gain_db(-12.0)
                                                             .with_gate_db(-50.0)
                                                             .with_integration_frames(9600.0)
                                                             .with_gate_frames(480.0)
                                                             .with_attack_frames(12000.0)
                                                             .with_release_frames(150000.0);

    /// from_spec(microphone_spec)'s numbers: the target and the limits in nepers, the gate as a mean
    /// square, the four one-poles' steps, the one channel's weight.
    inline constexpr catenae::agc_numbers<float, 1> microphone_numbers = {
        -0x1.26bb1cp+1f, 0x1.4f8b58p-17f, 0x1.61ad54p+1f,  -0x1.61ad54p+0f, 0x1.b4e248p-14f,
        0x1.10c84cp-9f,  0x1.5d82c2p-14f, 0x1.bf6414p-18f, {0x1p+0f}};
    inline constexpr auto microphone_design = catenae::agc_design<float, 1>::from_table(microphone_numbers);

    /// The microphone's rumble, taken out of the audio ahead of the leveler: a high-pass at 80 Hz.
    inline constexpr catenae::biquad_spec low_cut_spec = catenae::biquad_spec{}
                                                             .with_response(catenae::biquad_response::highpass)
                                                             .with_frequency(80.0 / 48000.0)
                                                             .with_q(0.7071);

    /// from_spec(low_cut_spec).
    inline constexpr auto low_cut = catenae::biquad_design<float, 1>::from_table(
        {{{0x1.fc3904p-1f, -0x1.fc3904p+0f, 0x1.fc3904p-1f, -0x1.fc3572p+0f, 0x1.f87928p-1f}}},
        {0x1.e54a56p-9f, 0x1.bc39d2p+6f, 24496, 2494, 0x1p-118f});
    // ANCHOR_END: microphone

    // ANCHOR: microphone_q4_27
    /// The microphone's three designs in Q4.27, made by from_spec() from the same specs, for its strip
    /// in q31 (leveling.h). The leveler's target and limits are bits in Q7.24; its gate is in units
    /// of the power, 2^-52 of full scale's at one channel; its four one-poles' coefficients are
    /// complements in Q0.32, 2^32 less the step; its weight is 1 in Q2.14. In q31 its numbers are
    /// the same: they depend on the channels alone.
    inline constexpr catenae::agc_numbers<std::int32_t, 1> microphone_numbers_q4_27 = {
        -55732705, 45035996274u, 66879246, -33439623, 4294519927u, 4286028762u, 4294609397u, 4294938663u, {16384}};
    inline constexpr auto microphone_design_q4_27 =
        catenae::agc_design<catenae::q4_27, 1>::from_table(microphone_numbers_q4_27);

    /// The high-pass: its row scaled by the L-infinity rule and rounded to Q2.30, no gain shift.
    inline constexpr auto low_cut_q4_27 = catenae::biquad_design<catenae::q4_27, 1>::from_table(
        {{{1065820264, -2131640529, 1065820265, -2131582088, 1057957146}}},
        {0x1.e54a56p-9f, 0x1.bc39d2p+6f, 6340, 2494, 0.0f});

    /// The ceiling of dynamics_tables.h, from_spec({-1 dB, release 2400}), in Q4.27's units.
    inline constexpr auto ceiling_design_q4_27 =
        catenae::limiter_design<catenae::q4_27>::from_table({-2786635, 119621677, 2146589050});
    // ANCHOR_END: microphone_q4_27

    // ANCHOR: programme
    /// A stereo programme at 48 kHz, leveled toward -23 LUFS: its level K-weighted, so the reference
    /// is BS.1770-4's -0.691 dB, raised or lowered by 12 dB at most, a mean over 19200 frames
    /// (400 ms, BS.1771-1's momentary loudness), the gain falling with a time of 1 s and rising
    /// with one of 3 s.
    inline constexpr catenae::agc_spec programme_spec = catenae::agc_spec{}
                                                            .with_target_db(-23.0)
                                                            .with_reference_db(-0.691)
                                                            .with_max_gain_db(12.0)
                                                            .with_min_gain_db(-12.0)
                                                            .with_gate_db(-50.0)
                                                            .with_integration_frames(19200.0)
                                                            .with_gate_frames(480.0)
                                                            .with_attack_frames(48000.0)
                                                            .with_release_frames(144000.0);

    /// from_spec(programme_spec)'s numbers: left and right weighed 1, as BS.1770-4 weighs them.
    inline constexpr catenae::agc_numbers<float, 2> programme_numbers = {
        -0x1.48c1fp+1f, 0x1.896ap-17f,   0x1.61ad54p+0f,  -0x1.61ad54p+0f,   0x1.b4e532p-15f,
        0x1.10c84cp-9f, 0x1.5d858ep-16f, 0x1.d2083cp-18f, {0x1p+0f, 0x1p+0f}};
    inline constexpr auto programme_design = catenae::agc_design<float, 2>::from_table(programme_numbers);
    // ANCHOR_END: programme

} // namespace example

#endif // CATENAE_EXAMPLES_LEVELING_TABLES_H
