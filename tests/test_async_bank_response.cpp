/// @file test_async_bank_response.cpp
/// @brief The asynchronous converter's banks measured on their own tables: a sine through the
/// resampler against the sine itself, delayed by the bank's group delay, and each prototype's
/// response against the spec it was designed from.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's async/tests/test_polyphase.cpp (FractionalDelayAccuracyBalanced
// and Transparent) and test_kaiser.cpp (the four PrototypeMeetsSpec cases and
// CompensatedBranchSumsAreUniform) at 4496888, with their bounds. The tables are SampleRateTap's
// bit for bit (CAT-ASYNC-BANK-001); what is measured here is what they do.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/async_bank.h"
#include "catenae/detail/async_resampler.h"
#include "catenae/sample_format.h"

namespace {

    constexpr double pi = 3.14159265358979323846;

    /// A unit sine at `nu` of the rate through the resampler over `Bank`, its position moving
    /// 1 + 1/257 input frames a frame, so that the phase's fraction sweeps the rows and the blend
    /// between them and slips every 257 frames: the worst departure of an output frame from the
    /// sine at that frame's own time, in dB of the sine. Its time is the newest input frame's index
    /// and the phase's fraction, less the bank's group delay, (L T - 1) / (2 L).
    template <typename T, typename Bank>
    double worst_delay_error_db(double nu) {
        using kernel                 = catenae::detail::async_resampler<T, 1, Bank::phases, Bank::taps, 16>;
        constexpr std::size_t frames = 2056; // SampleRateTap's count: 8 windows of 257 fractions
        std::vector<T>        in(frames + frames / 128 + Bank::taps + 32);
        for (std::size_t k = 0; k < in.size(); ++k) {
            in[k] = static_cast<T>(std::sin(2.0 * pi * nu * static_cast<double>(k)));
        }
        auto        st   = std::make_unique<typename kernel::state>(); // value-initialised: at rest
        std::size_t next = 0;
        auto        pop  = [&in, &next](T* dst, std::size_t most) noexcept {
            const std::size_t given = std::min(most, in.size() - next);
            std::copy(in.begin() + static_cast<std::ptrdiff_t>(next),
                              in.begin() + static_cast<std::ptrdiff_t>(next + given), dst);
            next += given;
            return given;
        };
        EXPECT_TRUE(kernel::prime(*st, pop));
        constexpr std::uint64_t step = 0xffffffffffffffffu / 257u;
        std::vector<T>          out(frames);
        const std::size_t       made = kernel::process(*st, Bank::template table<T>().data(), out.data(), frames,
                                                       static_cast<std::int64_t>(step), pop);
        EXPECT_EQ(made, frames);
        const double  delay  = static_cast<double>(Bank::group_delay.up) / static_cast<double>(Bank::group_delay.down);
        std::uint64_t phase  = 0;
        std::size_t   newest = Bank::taps - 1; // primed with the first Taps frames
        double        worst  = 0.0;
        for (std::size_t n = 0; n < made; ++n) {
            const std::uint64_t before = phase;
            phase += step;
            newest += phase < before ? 2u : 1u; // a wrap past 1 takes two frames
            const double at = static_cast<double>(newest) + static_cast<double>(phase) * 0x1p-64 - delay;
            worst           = std::max(worst, std::fabs(static_cast<double>(out[n]) - std::sin(2.0 * pi * nu * at)));
        }
        return 20.0 * std::log10(worst);
    }

    // The balanced bank in float and in double: SampleRateTap's bounds of -95 dB at 997 Hz, 4 and
    // 10 kHz and -65 dB at 19 kHz of 48 (FractionalDelayAccuracyBalanced). The error holds both
    // the blend's floor and the prototype's passband ripple, which reads here as its departure
    // from 1 (0.01 dB is -58.7 dB); a delay half a phase out reads -72 dB at 1 kHz.
    // @relation(CAT-ASYNC-RESAMPLER-009, scope=function)
    TEST(async_bank_response, ASineThroughBalancedIsTheSineDelayedByItsGroupDelay) {
        struct point {
            double hz;
            double bound_db;
        };
        for (const point p :
             {point{997.0, -95.0}, point{4000.0, -95.0}, point{10000.0, -95.0}, point{19000.0, -65.0}}) {
            const double f = worst_delay_error_db<float, catenae::async_balanced>(p.hz / 48000.0);
            const double d = worst_delay_error_db<double, catenae::async_balanced>(p.hz / 48000.0);
            std::printf("[ measured ] balanced, %5.0f Hz of 48 kHz: worst error float %.2f, double %.2f dB\n", p.hz, f,
                        d);
            EXPECT_LT(f, p.bound_db) << p.hz;
            EXPECT_LT(d, p.bound_db) << p.hz;
        }
    }

#ifndef CATENAE_TEST_EMULATED
    // What follows names the two large banks and sums every prototype's 4,096 to 40,960 taps at
    // some five hundred frequencies in double: the hosted legs' tests, the tables being every
    // target's bit for bit.

    // The transparent bank: -104 dB at 997 Hz and -80 dB at 19 kHz
    // (FractionalDelayAccuracyTransparent).
    // @relation(CAT-ASYNC-RESAMPLER-009, scope=function)
    TEST(async_bank_response, ASineThroughTransparentIsTheSineDelayedByItsGroupDelay) {
        struct point {
            double hz;
            double bound_db;
        };
        for (const point p : {point{997.0, -104.0}, point{19000.0, -80.0}}) {
            const double f = worst_delay_error_db<float, catenae::async_transparent>(p.hz / 48000.0);
            const double d = worst_delay_error_db<double, catenae::async_transparent>(p.hz / 48000.0);
            std::printf("[ measured ] transparent, %5.0f Hz of 48 kHz: worst error float %.2f, double %.2f dB\n", p.hz,
                        f, d);
            EXPECT_LT(f, p.bound_db) << p.hz;
            EXPECT_LT(d, p.bound_db) << p.hz;
        }
    }

    /// The prototype a ROM bank's double table holds, tap t of branch p at h[t L + p]: its rows
    /// read back, each tap-reversed.
    template <typename Bank>
    std::vector<double> prototype() {
        const auto          table = Bank::template table<double>();
        std::vector<double> h(Bank::phases * Bank::taps);
        for (std::size_t p = 0; p < Bank::phases; ++p) {
            for (std::size_t t = 0; t < Bank::taps; ++t) {
                h[t * Bank::phases + p] = table[p * Bank::taps + (Bank::taps - 1 - t)];
            }
        }
        return h;
    }

    /// The prototype's response at `f` of the rate, in dB of its gain at DC, `phases`: the sum
    /// itself, a term a tap, at the prototype's rate of `phases` times the rate.
    double response_db(const std::vector<double>& h, std::size_t phases, double f) {
        std::complex<double> sum{0.0, 0.0};
        for (std::size_t m = 0; m < h.size(); ++m) {
            sum += h[m] * std::polar(1.0, -2.0 * pi * f * static_cast<double>(m) / static_cast<double>(phases));
        }
        return 20.0 * std::log10(std::abs(sum) / static_cast<double>(phases));
    }

    /// What a bank's prototype measures against its spec.
    struct response {
        double passband_db; ///< the largest departure from 0 dB up to the passband's edge
        double stopband_db; ///< the highest level from the stopband's edge to three times the rate
        double zeros_db;    ///< the highest level at the rate, twice and three times it
        double sums_spread; ///< the largest branch sum less the smallest
        double sums_from_1; ///< the farthest a branch sum is from 1
    };

    /// SampleRateTap's sweep: the passband every 1/96 of the rate (500 Hz of 48 kHz), the
    /// stopband every 1/192 (250 Hz) out to three times the rate, and the rate's first three
    /// multiples.
    template <typename Bank>
    response measure() {
        const std::vector<double>      h    = prototype<Bank>();
        const catenae::async_bank_spec spec = Bank::spec;
        const double passband = static_cast<double>(spec.passband.up) / static_cast<double>(spec.passband.down);
        const double stopband = static_cast<double>(spec.stopband.up) / static_cast<double>(spec.stopband.down);
        response     r{0.0, -1000.0, -1000.0, 0.0, 0.0};
        for (std::size_t i = 0; static_cast<double>(i) / 96.0 <= passband; ++i) {
            r.passband_db =
                std::max(r.passband_db, std::fabs(response_db(h, Bank::phases, static_cast<double>(i) / 96.0)));
        }
        for (std::size_t i = 0; stopband + static_cast<double>(i) / 192.0 <= 3.0; ++i) {
            r.stopband_db =
                std::max(r.stopband_db, response_db(h, Bank::phases, stopband + static_cast<double>(i) / 192.0));
        }
        for (const double multiple : {1.0, 2.0, 3.0}) {
            r.zeros_db = std::max(r.zeros_db, response_db(h, Bank::phases, multiple));
        }
        double low  = 1e9;
        double high = -1e9;
        for (std::size_t p = 0; p < Bank::phases; ++p) {
            double sum = 0.0;
            for (std::size_t t = 0; t < Bank::taps; ++t) {
                sum += h[t * Bank::phases + p];
            }
            low  = std::min(low, sum);
            high = std::max(high, sum);
        }
        r.sums_spread = high - low;
        r.sums_from_1 = std::max(std::fabs(low - 1.0), std::fabs(high - 1.0));
        return r;
    }

    /// A bank against its own spec, as SampleRateTap holds its prototypes: flat within 0.01 dB to
    /// the passband's edge, at or under the attenuation less 1 dB from the stopband's edge on,
    /// and, with image zeros, under -150 dB at the rate's multiples with every branch summing to
    /// one value within 1e-12 and to 1 within 1e-9.
    template <typename Bank>
    void expect_meets_its_spec(const char* name) {
        const response                 r    = measure<Bank>();
        const catenae::async_bank_spec spec = Bank::spec;
        std::printf("[ measured ] %s: passband within %.5f dB, stopband %.2f dB (spec %.0f), at the rate's multiples "
                    "%.1f dB, branch sums spread %.3g and within %.3g of 1\n",
                    name, r.passband_db, r.stopband_db, -spec.attenuation_db, r.zeros_db, r.sums_spread, r.sums_from_1);
        EXPECT_LT(r.passband_db, 0.01);
        EXPECT_LT(r.stopband_db, -(spec.attenuation_db - 1.0));
        if (spec.image_zeros) {
            EXPECT_LT(r.zeros_db, -150.0);
            EXPECT_LT(r.sums_spread, 1e-12);
            EXPECT_LT(r.sums_from_1, 1e-9);
        }
    }

    // @relation(CAT-ASYNC-BANK-006, scope=function)
    TEST(async_bank_response, FastMeetsItsSpec) {
        expect_meets_its_spec<catenae::async_fast>("fast");
    }

    // @relation(CAT-ASYNC-BANK-006, scope=function)
    TEST(async_bank_response, BalancedMeetsItsSpec) {
        expect_meets_its_spec<catenae::async_balanced>("balanced");
    }

    // @relation(CAT-ASYNC-BANK-006, scope=function)
    TEST(async_bank_response, ProgramMeetsItsSpec) {
        expect_meets_its_spec<catenae::async_program>("program");
    }

    // @relation(CAT-ASYNC-BANK-006, scope=function)
    TEST(async_bank_response, TransparentMeetsItsSpec) {
        expect_meets_its_spec<catenae::async_transparent>("transparent");
    }
#endif // CATENAE_TEST_EMULATED

} // namespace
