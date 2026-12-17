/// @file echo_tables.h
/// @brief The echo example's designs as tables in ROM, each beside the spec it was made from: the
/// canceller and the residual suppressor behind it at 48 kHz and at 16 kHz, in hops of 256 frames,
/// and the NLMS core at 48 kHz (guide: Echo).
//
// Copyright 2026 Timothy Place
//
// The numbers were printed in hexadecimal, so that every bit is written, by from_spec() on the
// hosted Linux leg's build (GCC 13, glibc's exp, log and pow), from the specs beside them; the
// battery checks each table against from_spec() of its spec on every leg (test_echo_example.cpp,
// the tests TheExample...WhatFromSpecGives). Nothing here runs a designer: an image of these tables
// links no software double. Counts are in hops of 256 frames: at 48 kHz a hop is 5.3 ms, at 16 kHz
// 16 ms.

#ifndef CATENAE_EXAMPLES_ECHO_TABLES_H
#define CATENAE_EXAMPLES_ECHO_TABLES_H


#include "catenae/canceller.h"
#include "catenae/residual_suppressor.h"

namespace example {

    /// The hop: 256 frames, the suppressor's segment and the canceller's.
    inline constexpr std::size_t echo_hop = 256;

    /// The canceller at 48 kHz: one far end, one microphone, 8 partitions of 256, 2048 taps or
    /// 43 ms of room.
    using echo_canceller_48k = catenae::canceller<float, 1, 1, echo_hop, 8>;

    /// The canceller at 16 kHz: 4 partitions, 1024 taps or 64 ms of room.
    using echo_canceller_16k = catenae::canceller<float, 1, 1, echo_hop, 4>;

    /// The suppressor behind either, its noise floor read over 8 hops.
    using echo_suppressor = catenae::residual_suppressor<float, 1, 1, echo_hop, 8>;

    /// The NLMS core at 48 kHz, the same geometry: the lighter update, without the Kalman core's
    /// latch, rescue and narrowband guard.
    using echo_nlms_48k = catenae::canceller<float, 1, 1, echo_hop, 8, catenae::nlms>;


    // ANCHOR: canceller_48k
    /// The echo preset at 48 kHz: the Kalman core with A 0.9998 a hop, an initial uncertainty of
    /// 10, the novelty discount, the narrowband guard at 0.8 and a rescue after a path change.
    inline constexpr echo_canceller_48k::spec_type canceller_48k_spec = echo_canceller_48k::spec_type::echo(48000.0f);

    /// from_spec(canceller_48k_spec)'s numbers.
    inline constexpr catenae::canceller_numbers<float> canceller_48k_numbers{0x1.ffe5cap-1f,
                                                                             0x1.ccccccp-1f,
                                                                             0x1.4p+3f,
                                                                             0x1p+0f,
                                                                             0x1.197998p-40f,
                                                                             0x0p+0f,
                                                                             0x0p+0f,
                                                                             0x0p+0f,
                                                                             0x1.99999ap-1f,
                                                                             187u,
                                                                             true,
                                                                             true,
                                                                             0x1.ccccccp-1f,
                                                                             20u,
                                                                             0x1p+4f,
                                                                             0x1p-1f,
                                                                             24u,
                                                                             375u,
                                                                             0x1.ff7ceep-1f,
                                                                             0x1p+1f,
                                                                             56u};

    /// The design, a constant.
    inline constexpr echo_canceller_48k::design_type canceller_48k =
        echo_canceller_48k::design_type::from_table(canceller_48k_numbers);
    // ANCHOR_END: canceller_48k


    // ANCHOR: suppressor_48k
    /// The suppressor's echo preset at 48 kHz and hop 256: 40 dB of suppression at most, the band
    /// below 300 Hz capped at 1.5 dB until the canceller is certified there, the comfort fill on, and
    /// 14 dB more while the far end is active, once the canceller has converged.
    inline constexpr echo_suppressor::spec_type suppressor_48k_spec =
        echo_suppressor::spec_type::echo(48000.0f, echo_hop);

    /// from_spec(suppressor_48k_spec)'s numbers.
    inline constexpr catenae::residual_suppressor_numbers<float> suppressor_48k_numbers{0x1.47ae14p-7f,
                                                                                        0x1.333334p+0f,
                                                                                        0x1.e66666p-1f,
                                                                                        0x1.ccccccp-1f,
                                                                                        0x1.f5c29p-1f,
                                                                                        0x1.b33334p-1f,
                                                                                        0x1p+2f,
                                                                                        13u,
                                                                                        0x1.aecb58p-1f,
                                                                                        56u,
                                                                                        0x1.ccccccp-1f,
                                                                                        128u,
                                                                                        0x1p+2f,
                                                                                        true,
                                                                                        625341585u,
                                                                                        0x1.98a136p-3f,
                                                                                        0x1p+4f,
                                                                                        0x1.ccccccp-1f,
                                                                                        20u,
                                                                                        431u};

    /// The design, a constant.
    inline constexpr echo_suppressor::design_type suppressor_48k =
        echo_suppressor::design_type::from_table(suppressor_48k_numbers);
    // ANCHOR_END: suppressor_48k


    /// The echo preset at 16 kHz.
    inline constexpr echo_canceller_16k::spec_type canceller_16k_spec = echo_canceller_16k::spec_type::echo(16000.0f);

    /// from_spec(canceller_16k_spec)'s numbers.
    inline constexpr catenae::canceller_numbers<float> canceller_16k_numbers{0x1.ffe5cap-1f,
                                                                             0x1.753f7ap-1f,
                                                                             0x1.4p+3f,
                                                                             0x1p+0f,
                                                                             0x1.197998p-40f,
                                                                             0x0p+0f,
                                                                             0x0p+0f,
                                                                             0x0p+0f,
                                                                             0x1.99999ap-1f,
                                                                             62u,
                                                                             true,
                                                                             true,
                                                                             0x1.ccccccp-1f,
                                                                             20u,
                                                                             0x1p+4f,
                                                                             0x1p-1f,
                                                                             8u,
                                                                             125u,
                                                                             0x1.ff7ceep-1f,
                                                                             0x1p+1f,
                                                                             18u};

    /// The design, a constant.
    inline constexpr echo_canceller_16k::design_type canceller_16k =
        echo_canceller_16k::design_type::from_table(canceller_16k_numbers);


    /// The suppressor's echo preset at 16 kHz and hop 256.
    inline constexpr echo_suppressor::spec_type suppressor_16k_spec =
        echo_suppressor::spec_type::echo(16000.0f, echo_hop);

    /// from_spec(suppressor_16k_spec)'s numbers.
    inline constexpr catenae::residual_suppressor_numbers<float> suppressor_16k_numbers{0x1.47ae14p-7f,
                                                                                        0x1.333334p+0f,
                                                                                        0x1.b6f9dap-1f,
                                                                                        0x1.ccccccp-1f,
                                                                                        0x1.e1e3ecp-1f,
                                                                                        0x1.3a6e98p-1f,
                                                                                        0x1p+2f,
                                                                                        39u,
                                                                                        0x1.aecb58p-1f,
                                                                                        18u,
                                                                                        0x1.753f7ap-1f,
                                                                                        42u,
                                                                                        0x1.666666p+2f,
                                                                                        true,
                                                                                        625341585u,
                                                                                        0x1.98a136p-3f,
                                                                                        0x1p+4f,
                                                                                        0x1.ccccccp-1f,
                                                                                        20u,
                                                                                        151u};

    /// The design, a constant.
    inline constexpr echo_suppressor::design_type suppressor_16k =
        echo_suppressor::design_type::from_table(suppressor_16k_numbers);


    /// The NLMS core's defaults at 48 kHz: a step of 0.5 and a relative regularization of 1e-2.
    inline constexpr echo_nlms_48k::spec_type nlms_48k_spec = echo_nlms_48k::spec_type::defaults(48000.0f);

    /// from_spec(nlms_48k_spec)'s numbers.
    inline constexpr catenae::canceller_numbers<float, catenae::nlms> nlms_48k_numbers{
        true, true, 0x1p-1f, 0x1.197998p-40f, 0x0p+0f, 0x1.47ae14p-7f, 0x1.e66666p-1f, false, 0x0p+0f, 0x0p+0f};

    /// The design, a constant.
    inline constexpr echo_nlms_48k::design_type nlms_48k = echo_nlms_48k::design_type::from_table(nlms_48k_numbers);

} // namespace example

#endif // CATENAE_EXAMPLES_ECHO_TABLES_H
