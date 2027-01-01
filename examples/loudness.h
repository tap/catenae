/// @file loudness.h
/// @brief A stereo programme's loudness and true peak, each a tap in one chain, at 48 kHz, as
/// ITU-R BS.1770-4 and EBU Tech 3341 measure them (guide: Loudness and true peak).
//
// Copyright 2026 Timothy Place
//
// The K-weighting is BS.1770-4's Tables 1 and 2 in float, with the numbers from_spec(loudness_spec{48000.0}) stores
// beside them (printed by it on the hosted Linux leg's build, GCC 13, glibc); the battery checks
// the table against from_spec() on every leg (test_loudness.cpp, ExampleTableIsTheStandards). Nothing
// here runs a designer: an image of this chain links no software double.

#ifndef CATENAE_EXAMPLES_LOUDNESS_H
#define CATENAE_EXAMPLES_LOUDNESS_H


#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/loudness_meter.h"
#include "catenae/named.h"
#include "catenae/tap.h"
#include "catenae/true_peak_meter.h"

namespace example {

    // ANCHOR: k_weighting
    /// k_weighting_design<float>::from_spec(loudness_spec{48000.0}): the standard's own two sections, in ROM.
    inline constexpr auto k_weighting_48k = catenae::biquad_design<float, 2>::from_table(
        {{{1.53512485958697f, -2.69169618940638f, 1.19839281085285f, -1.69065929318241f, 0.73248077421585f},
          {1.0f, -2.0f, 1.0f, -1.99004745483398f, 0.99007225036621f}}},
        {-0x1.4e85a8p+0f, 0x1.259e56p+1f, 36967, 4578, 0x1.0ae50ap-106f});
    // ANCHOR_END: k_weighting

    /// k_weighting_design<q31>::from_spec(loudness_spec{48000.0}): the two sections scaled by the L-infinity rule and
    /// rounded to Q2.30, the high-pass's numerator halved by a gain shift of 1 (printed by from_spec() as
    /// the float table was; test_loudness.cpp checks them).
    inline constexpr auto k_weighting_48k_q31 = catenae::biquad_design<catenae::q31, 2>::from_table(
        {{{1040043207, -1823617356, 811908096, -1815331593, 786495243},
          {850867757, -1701735515, 850867757, -2136797184, 1063081984}}},
        {-0x1.4e85b2p+0f, 0x1.259eap+1f, 10474, 4578, 0.0f}, 1);

    // ANCHOR: meters
    /// A result every 20 ms (960 frames, five to BS.1770-4's 100 ms step): loudness momentary,
    /// short-term and integrated, left and right weighed 1; true peak over the last second.
    using loudness_t  = catenae::loudness_meter<float, 2, 960, 5>;
    using true_peak_t = catenae::true_peak_meter<float, 2, 960, 48000>;

    /// What the chain finds each meter by.
    struct loudness;
    struct true_peak;

    /// Each meter a tap: the audio passes through both unchanged.
    inline constexpr auto programme_meters =
        catenae::name<loudness>(catenae::tap{loudness_t::from_table(k_weighting_48k, {1.0f, 1.0f})})
        | catenae::name<true_peak>(catenae::tap{true_peak_t{}});
    using programme_meters_t = decltype(programme_meters);

    static_assert(programme_meters_t::is_frame_synchronous
                  && programme_meters_t::exact_latency == catenae::ratio{0, 1});
    static_assert(loudness_t::hop_frames == true_peak_t::hop_frames, "one hop for both");
    // ANCHOR_END: meters

} // namespace example

#endif // CATENAE_EXAMPLES_LOUDNESS_H
