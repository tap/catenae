/// @file test_async_channels.cpp
/// @brief The asynchronous converter's channels: each comes out with its own tone at full quality
/// and nothing measurable of any other's.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's async/tests/test_multichannel.cpp (Independence12chFloat,
// Independence16chQ15) at 4496888, with their bounds: the test that catches a channel permuted or
// leaking into another, which no measurement of one channel can see. The fingerprints against
// SampleRateTap are mono and stereo. Its short runs at 5 and 7 channels are aimed at its own
// kernel's tiling of the channels, which this resampler does not have (one dot a channel); what
// the emulated legs run here is the silent channel below.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async.h"
#include "catenae/async_bank.h"
#include "catenae/sample_format.h"
#include "test_async_signal.h"

namespace {

    namespace sig = catenae_test::async_signal;
    namespace an  = catenae_test::analysis;

    constexpr double k_rate  = 48000.0;
    constexpr double k_ratio = 1.0 + 200e-6;
    constexpr double k_level = 0.4;

    template <typename S>
    class async_channels : public ::testing::Test {};

    using formats = ::testing::Types<float, catenae::q15>;
    TYPED_TEST_SUITE(async_channels, formats, );

    // One channel of five carries a 1 kHz sine at 0.4 and the others silence, each channel in
    // turn, 0.1 s in 8-frame buffers at +200 ppm: the tone comes out on its own channel and every
    // frame of the others is exactly zero, in float as in q15 (a sum of zeros has no rounding).
    // @relation(CAT-ASYNC-RESAMPLER-008, scope=function)
    TYPED_TEST(async_channels, ASilentChannelStaysSilentBesideATone) {
        using format                   = TypeParam;
        constexpr std::size_t channels = 5;
        using link                     = catenae::async<format, channels, 256, 48, 8, catenae::async_balanced>;
        const link   j{};
        const double w = 2.0 * sig::pi * 1000.0 / k_rate;
        for (std::size_t driven = 0; driven < channels; ++driven) {
            sig::link<link> l(j, sig::pacing{k_rate * k_ratio, k_rate, 8, 8});
            std::size_t     leaked = 0;
            double          peak   = 0.0;
            l.run(
                0.1,
                [w, driven](std::uint64_t i, std::size_t c) {
                    return c == driven ? k_level * std::sin(w * static_cast<double>(i)) : 0.0;
                },
                [&](const catenae::storage_t<format>* out, std::size_t frames, std::size_t, double) {
                    for (std::size_t n = 0; n < frames; ++n) {
                        for (std::size_t c = 0; c < channels; ++c) {
                            const double y = sig::from_storage<format>(out[n * channels + c]);
                            if (c == driven) {
                                peak = std::max(peak, std::fabs(y));
                            }
                            else if (y < 0.0 || y > 0.0) {
                                ++leaked;
                            }
                        }
                    }
                });
            EXPECT_EQ(leaked, 0u) << "channel " << driven;
            EXPECT_NEAR(peak, k_level, 0.01) << "channel " << driven;
        }
    }

#ifndef CATENAE_TEST_EMULATED
    // The two runs below are 40 s a frame at a time over 12 and 16 channels, each channel then
    // fitted for every channel's tone: the hosted legs' tests.

    /// A tone of its own for each channel, none a harmonic of another, all in the flat passband
    /// up to 16 channels (600 + 731 x 15 = 11,565 Hz).
    double channel_hz(std::size_t c) noexcept {
        return 600.0 + 731.0 * static_cast<double>(c);
    }

    /// What one channel measured.
    struct channel_result {
        double amplitude;    ///< its own tone's, fitted
        double snr_db;       ///< its own tone over what the fit leaves
        double crosstalk_db; ///< the largest of the other channels' tones, over its own
    };

    /// `Ch` tones through one converter at +200 ppm, a frame a push and a pull for 40 s, the last
    /// second judged a channel at a time: its own tone by a tracked fit and then removed, and
    /// every other channel's frequency fitted on what is left, so the own tone's leakage in a
    /// one-second window cannot pass for crosstalk.
    template <typename S, std::size_t Ch>
    std::vector<channel_result> measure() {
        using link                               = catenae::async<S, Ch, 256, 48, 1, catenae::async_balanced>;
        constexpr double                 seconds = 40.0;
        const link                       j{};
        sig::link<link>                  l(j, sig::pacing{k_rate * k_ratio, k_rate, 1, 1});
        std::vector<std::vector<double>> tail(Ch);
        for (std::vector<double>& t : tail) {
            t.reserve(static_cast<std::size_t>(k_rate) + 16);
        }
        l.run(
            seconds,
            [](std::uint64_t i, std::size_t c) {
                const double w = 2.0 * sig::pi * channel_hz(c) / k_rate;
                return k_level * std::sin(w * static_cast<double>(i) + 0.7 * static_cast<double>(c));
            },
            [&](const catenae::storage_t<S>* out, std::size_t frames, std::size_t, double t) {
                if (t >= seconds - 1.0) {
                    for (std::size_t n = 0; n < frames; ++n) {
                        for (std::size_t c = 0; c < Ch; ++c) {
                            tail[c].push_back(sig::from_storage<S>(out[n * Ch + c]));
                        }
                    }
                }
            });
        EXPECT_EQ(l.report().underruns, 0u);
        EXPECT_TRUE(sig::locked(l.report()));

        std::vector<channel_result> results;
        for (std::size_t c = 0; c < Ch; ++c) {
            std::vector<double>& x   = tail[c];
            const an::sine_fit   own = an::fit_sine_tracked(x, channel_hz(c) / k_rate * k_ratio);
            const double         w   = 2.0 * sig::pi * own.freq_norm;
            const double         a   = own.amplitude * std::cos(own.phase);
            const double         b   = own.amplitude * std::sin(own.phase);
            for (std::size_t n = 0; n < x.size(); ++n) {
                const double ph = w * static_cast<double>(n);
                x[n] -= a * std::sin(ph) + b * std::cos(ph) + own.dc;
            }
            double worst = -300.0;
            for (std::size_t k = 0; k < Ch; ++k) {
                if (k != c) {
                    const an::sine_fit leak = an::fit_sine(x, channel_hz(k) / k_rate * k_ratio);
                    worst                   = std::max(worst, 20.0 * std::log10(leak.amplitude / own.amplitude));
                }
            }
            results.push_back({own.amplitude, an::snr_db(own), worst});
        }
        return results;
    }

    /// The worst of each number over the channels, printed, and each channel held to the bounds.
    void expect_independent(const std::vector<channel_result>& results, double snr_floor_db, double crosstalk_most_db) {
        double snr   = 400.0;
        double cross = -400.0;
        for (std::size_t c = 0; c < results.size(); ++c) {
            EXPECT_NEAR(results[c].amplitude, k_level, 0.01) << "channel " << c;
            EXPECT_GT(results[c].snr_db, snr_floor_db) << "channel " << c;
            EXPECT_LT(results[c].crosstalk_db, crosstalk_most_db) << "channel " << c;
            snr   = std::min(snr, results[c].snr_db);
            cross = std::max(cross, results[c].crosstalk_db);
        }
        std::printf("[ measured ] %u channels: the lowest SNR %.2f dB, the most of another channel's tone %.2f dB\n",
                    static_cast<unsigned>(results.size()), snr, cross);
    }

    // Twelve channels in float (7.1.4): each within 0.01 of its level, over 100 dB, and under
    // -100 dB of any other channel's tone (MultiChannel.Independence12chFloat).
    // @relation(CAT-ASYNC-RESAMPLER-008, scope=function)
    TEST(async_channels_long, TwelveChannelsInFloatKeepTheirOwnTones) {
        expect_independent(measure<float, 12>(), 100.0, -100.0);
    }

    // Sixteen channels in q15: over 72 dB, the format's own floor, and under -72 dB of any other
    // channel's tone (MultiChannel.Independence16chQ15).
    // @relation(CAT-ASYNC-RESAMPLER-008, scope=function)
    TEST(async_channels_long, SixteenChannelsInQ15KeepTheirOwnTones) {
        expect_independent(measure<catenae::q15, 16>(), 72.0, -72.0);
    }
#endif // CATENAE_TEST_EMULATED

} // namespace
