/// @file feedback_tables.h
/// @brief The feedback example's designs as tables in ROM, each beside the spec it was made from:
/// the canceller on the speech cascade with its howl guard at 48 kHz in hops of 64 frames, and the
/// same at hops of 256, with the warped predictor's numbers for music (guide: Feedback).
//
// Copyright 2026 Timothy Place
//
// The numbers were printed in hexadecimal, so that every bit is written, by from_spec() on the
// hosted Linux leg's build (GCC 13, glibc's exp, log and pow), from the specs beside them; the
// battery checks each table against from_spec() of its spec on every leg (test_feedback_example.cpp,
// the tests TheExample...WhatFromSpecGives). Nothing here runs a designer: an image of these tables
// links no software double. The guard's counts are in hops: at 48 kHz a hop of 64 frames is
// 1.33 ms, one of 256 is 5.33 ms.

#ifndef CATENAE_EXAMPLES_FEEDBACK_TABLES_H
#define CATENAE_EXAMPLES_FEEDBACK_TABLES_H


#include "catenae/canceller.h"
#include "catenae/howl_detector.h"
#include "catenae/howl_guard.h"

namespace example {

    /// The rate.
    inline constexpr float feedback_rate = 48000.0f;

    /// The speech cascade: a predictor of order 16 and a pitch tap at lags up to 400 frames, fitted
    /// to 1024 frames of residual.
    using speech = catenae::speech_prewhitening<float, 16, 400, 1024>;

    /// The warped predictor of order 16 over 1024 frames, for music.
    using warped = catenae::warped_prewhitening<float, 16, 1024>;

    /// The howl guard over one microphone, its detector's 32 bands decided every 64 frames.
    using guard_64 = catenae::howl_guard<float, 1>;

    /// The same at hops of 256 frames, the detector deciding every hop.
    using guard_256 = catenae::howl_guard<float, 1, catenae::howl_detector<float, 1, 32, 256>>;

    /// The canceller: one feed, one microphone, 16 partitions of 64 frames, 1024 taps or 21 ms of
    /// room, on the speech cascade, under the guard.
    using feedback_canceller = catenae::canceller<float, 1, 1, 64, 16, catenae::kalman, speech, guard_64>;

    /// The same at hops of 256, 8 partitions, 2048 taps.
    using feedback_canceller_256 = catenae::canceller<float, 1, 1, 256, 8, catenae::kalman, speech, guard_256>;


    // ANCHOR: spec
    /// The feedback preset at 48 kHz and hop 64: the Kalman core with A 0.9995 a hop and an
    /// initial uncertainty of 1, no rescue; the speech cascade at its defaults; the guard at its
    /// preset, its detector fitted to the rate and the hop. Its transient floor is turned on at 4:
    /// a bin whose error passes 4 times its noise estimate takes the error as its noise, so a
    /// talker who starts again out of a pause in a quiet room does not throw the filter off. The
    /// preset leaves it off, and on such a talker a loop under it diverges.
    inline constexpr feedback_canceller::spec_type feedback_spec =
        feedback_canceller::spec_type::feedback(feedback_rate, 64).with_transient_floor(4.0f);
    // ANCHOR_END: spec

    /// The feedback preset at hop 256, its transient floor at 4 too.
    inline constexpr feedback_canceller_256::spec_type feedback_256_spec =
        feedback_canceller_256::spec_type::feedback(feedback_rate, 256).with_transient_floor(4.0f);


    /// from_spec(feedback_spec)'s core, and from_spec(feedback_256_spec)'s: the preset gives its
    /// core's numbers per hop at every hop, and the floor is a ratio, the same at both.
    inline constexpr catenae::canceller_numbers<float> core_numbers{0x1.ffbe76p-1f,
                                                                    0x1.ccccccp-1f,
                                                                    0x1p+0f,
                                                                    0x1p+0f,
                                                                    0x1.197998p-40f,
                                                                    0x1p+2f,
                                                                    0x0p+0f,
                                                                    0x0p+0f,
                                                                    0x0p+0f,
                                                                    0u,
                                                                    true,
                                                                    true,
                                                                    0x1.ccccccp-1f,
                                                                    20u,
                                                                    0x1p+4f,
                                                                    0x0p+0f,
                                                                    24u,
                                                                    375u,
                                                                    0x1.ff7ceep-1f,
                                                                    0x1p+1f,
                                                                    56u};

    /// The speech cascade's numbers, either preset's: lags 32 to 400, a largest gain of 0.9 and a
    /// voicing of 0.3.
    inline constexpr catenae::prewhitening_numbers<float> speech_numbers{
        16u, 0x1.a36e2ep-14f, 1024u, 32u, 400u, 0x1.ccccccp-1f, 0x1.333334p-2f, 0x0p+0f};

    /// The warped predictor's, from the same specs with `warped`: each section's coefficient 0.5.
    inline constexpr catenae::prewhitening_numbers<float> warped_numbers{16u, 0x1.a36e2ep-14f, 1024u,   0u,
                                                                         0u,  0x0p+0f,         0x0p+0f, 0x1p-1f};


    /// from_spec(feedback_spec)'s guard: MuTap's policy, its counts at hops of 64.
    inline constexpr catenae::howl_guard_numbers<float> guard_64_numbers{0x1.814634p-1f,
                                                                         0x1.0e91fap-8f,
                                                                         0x1.96b23p-1f,
                                                                         -0x1.ep+4f,
                                                                         0x1.4p+4f,
                                                                         0x1.8p+1f,
                                                                         0x0p+0f,
                                                                         0x1.009b9cp-1f,
                                                                         0x1.f2c9bp-1f,
                                                                         0x1p+2f,
                                                                         0x1.8p+1f,
                                                                         225u,
                                                                         1125u,
                                                                         750u,
                                                                         7500u,
                                                                         3750u,
                                                                         7500u,
                                                                         45000u,
                                                                         42u,
                                                                         22500u,
                                                                         240u,
                                                                         9600u,
                                                                         3u,
                                                                         false,
                                                                         true};

    /// Its detector's: 32 bands from 150 Hz to 16 kHz, a loop of 480 frames until the loop writes
    /// its own.
    inline constexpr catenae::howl_detector_numbers<float> detector_64_numbers{0x1.77p+15f,
                                                                               64u,
                                                                               -0x1.d49a78p+2f,
                                                                               -0x1.2b8032p-1f,
                                                                               0x1.cp+3f,
                                                                               0x1.fddfp-1f,
                                                                               0x1.ffc966p-1f,
                                                                               16u,
                                                                               0x1.ep+8f,
                                                                               0x1.333334p-2f,
                                                                               0x1.47ae16p-5f,
                                                                               0x1.fc5ebcp+2f,
                                                                               0x1.2p+7f,
                                                                               0x1.4p+4f,
                                                                               true,
                                                                               0x1.013798p-2f,
                                                                               0x1.3c3a4ep+8f,
                                                                               0x1.fc5ebcp+2f,
                                                                               0x1.5d7p-12f,
                                                                               150u,
                                                                               0x1.fc9918p-1f,
                                                                               0x1.ff25bap-1f};

    // ANCHOR: design
    /// The guard, a constant.
    inline constexpr guard_64 guard_64_design =
        guard_64::from_table(guard_64_numbers, catenae::howl_detector<float, 1>::from_table(detector_64_numbers));

    /// The canceller's design, a constant: the core, the speech cascade and the guard.
    inline constexpr feedback_canceller::design_type feedback_design =
        feedback_canceller::design_type::from_table(core_numbers, speech_numbers, guard_64_design);
    // ANCHOR_END: design


    /// from_spec(feedback_256_spec)'s guard: its counts at hops of 256.
    inline constexpr catenae::howl_guard_numbers<float> guard_256_numbers{0x1.814634p-1f,
                                                                          0x1.0e91fap-8f,
                                                                          0x1.96b23p-1f,
                                                                          -0x1.ep+4f,
                                                                          0x1.4p+4f,
                                                                          0x1.8p+1f,
                                                                          0x0p+0f,
                                                                          0x1.009b9cp-1f,
                                                                          0x1.cd297ap-1f,
                                                                          0x1p+2f,
                                                                          0x1.8p+1f,
                                                                          57u,
                                                                          282u,
                                                                          188u,
                                                                          1875u,
                                                                          938u,
                                                                          1875u,
                                                                          11250u,
                                                                          11u,
                                                                          5625u,
                                                                          240u,
                                                                          9600u,
                                                                          3u,
                                                                          false,
                                                                          true};

    /// Its detector's.
    inline constexpr catenae::howl_detector_numbers<float> detector_256_numbers{0x1.77p+15f,
                                                                                256u,
                                                                                -0x1.d49a78p+2f,
                                                                                -0x1.2b8032p-1f,
                                                                                0x1.cp+3f,
                                                                                0x1.fddfp-1f,
                                                                                0x1.ffc966p-1f,
                                                                                4u,
                                                                                0x1.ep+8f,
                                                                                0x1.333334p-2f,
                                                                                0x1.47ae16p-3f,
                                                                                0x1.fc5ebcp+2f,
                                                                                0x1.2p+5f,
                                                                                0x1.4p+4f,
                                                                                true,
                                                                                0x1.013798p-2f,
                                                                                0x1.3c3a4ep+8f,
                                                                                0x1.fc5ebcp+2f,
                                                                                0x1.5d4cp-10f,
                                                                                38u,
                                                                                0x1.f286fp-1f,
                                                                                0x1.fc9918p-1f};

    /// The guard at hops of 256, a constant.
    inline constexpr guard_256 guard_256_design = guard_256::from_table(
        guard_256_numbers, catenae::howl_detector<float, 1, 32, 256>::from_table(detector_256_numbers));

    /// The canceller's design at hops of 256, a constant.
    inline constexpr feedback_canceller_256::design_type feedback_256_design =
        feedback_canceller_256::design_type::from_table(core_numbers, speech_numbers, guard_256_design);

} // namespace example

#endif // CATENAE_EXAMPLES_FEEDBACK_TABLES_H
