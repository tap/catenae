/// @file test_bridge_cross_validation.cpp
/// @brief bridge against the asynchronous converter's fractional resampler at a pinned rate
/// (CAT-BRIDGE-007): SampleRateTap's cross-validation (its R4), ported.
//
// Copyright 2026 Timothy Place
//
// SampleRateTap's bridge/tests/test_cross_validation.cpp at 4496888 (NOTICE.md): the resampler,
// the async engine's datapath interpolating between the rows of a power-of-two phase table, is
// driven at the pinned rate 1 + eps = M / L input frames an output, no servo, over the same input
// and the same plain Kaiser prototype (bridge's cutoff, beta and taps a phase; no image zeros).
// The exact rational machine and the interpolated one agree within the interpolation floor of the
// asynchronous table, on every phase of the superblock, in both directions.
//
// Alignment, as there: the resampler is primed with T - 1 zeros and then the input, so its first
// window is bridge's zero-primed first window; it consumes its advance before each dot, so its
// output n is bridge's output n + 1. Its first step also carries delta = 1/(2L) - 1/(2 L_async)
// input frames, the difference between the two tables' centres of the same continuous filter.
// Here the steps are exact Q0.64 fractions, where SampleRateTap's are rounded doubles.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "bridge_vectors.h"
#include "catenae/async_bank.h"
#include "catenae/bridge.h"
#include "catenae/detail/async_resampler.h"

namespace {

    namespace vectors = catenae_test::bridge_vectors;

    /// floor(num 2^64 / den) for num < den <= 2^32: a Q0.64 fraction, by long division.
    std::uint64_t q64(std::uint64_t num, std::uint64_t den) {
        std::uint64_t q = 0;
        std::uint64_t r = num;
        for (int i = 0; i < 64; ++i) {
            r <<= 1u;
            q <<= 1u;
            if (r >= den) {
                r -= den;
                q |= 1u;
            }
        }
        return q;
    }

    /// The worst disagreement on any phase, every phase seen.
    struct agreement {
        double      worst;  ///< the largest |async - bridge|
        std::size_t phases; ///< the phases of bridge's superblock compared
    };

    /// bridge at `Ratio`, economy, against the resampler over a bank of `Phases`.
    template <typename Ratio, std::size_t Phases>
    agreement cross_validate() {
        using stage                  = catenae::bridge<float, 1, Ratio, catenae::economy>;
        constexpr std::size_t l      = Ratio::up;
        constexpr std::size_t m      = Ratio::down;
        constexpr std::size_t taps   = stage::row_length();
        constexpr std::size_t frames = sizeof vectors::input / sizeof vectors::input[0];
        constexpr bool        up     = l > m;

        // bridge: the exact rational machine.
        const stage           exact{};
        const auto            st = std::make_unique<typename stage::state>();
        catenae::no_workspace ws{};
        exact.reset(*st);
        std::vector<float> y_exact(stage::outputs_from_rest(frames));
        exact.run(*st, ws, catenae::span<const float>(vectors::input, frames),
                  catenae::span<float>(y_exact.data(), y_exact.size()));

        // The same prototype over the asynchronous bank: bridge's edges as fractions of its input
        // rate (the passband 18 kHz, the stopband the output's Nyquist frequency), its stopband.
        using design = catenae::async_bank_design<float, Phases, taps>;
        const catenae::async_bank_spec spec{up ? catenae::ratio{20, 49} : catenae::ratio{3, 8},
                                            up ? catenae::ratio{80, 147} : catenae::ratio{147, 320}, 70.0, false};
        std::vector<float>  table(design::table_size);
        std::vector<double> work(design::workspace_size);
        const auto          made =
            design::from_spec(spec, catenae::span<float, design::table_size>(table.data(), design::table_size),
                              catenae::span<double, design::workspace_size>(work.data(), design::workspace_size));
        EXPECT_TRUE(made.has_value());

        using resampler = catenae::detail::async_resampler<float, 1, Phases, taps, 16>;
        const auto rs   = std::make_unique<typename resampler::state>();
        resampler::reset(*rs);
        std::vector<float> src(taps - 1, 0.0f);
        src.insert(src.end(), vectors::input, vectors::input + frames);
        std::size_t fed = 0;
        const auto  pop = [&](float* dst, std::size_t most) noexcept {
            std::size_t n = 0;
            while (n < most && fed < src.size()) {
                dst[n++] = src[fed++];
            }
            return n;
        };
        EXPECT_TRUE(resampler::prime(*rs, pop));

        // 1 + eps = M / L input frames an output; delta = (L_async - L) / (2 L L_async).
        const std::int64_t eps =
            up ? -static_cast<std::int64_t>(q64(l - m, l)) : static_cast<std::int64_t>(q64(m - l, l));
        const std::int64_t delta = static_cast<std::int64_t>(q64(Phases - l, 2 * l * Phases));
        std::vector<float> y_async(y_exact.size());
        std::size_t        got = resampler::process(*rs, table.data(), y_async.data(), 1, eps + delta, pop);
        got += resampler::process(*rs, table.data(), y_async.data() + 1, y_async.size() - 1, eps, pop);
        EXPECT_GE(got + taps, y_exact.size());

        std::vector<double> worst_by_phase(l, -1.0);
        double              worst = 0.0;
        for (std::size_t n = 0; n + 1 < y_exact.size() && n < got; ++n) {
            const std::size_t phase = ((n + 1) * m) % l;
            const double      d     = std::fabs(static_cast<double>(y_async[n]) - static_cast<double>(y_exact[n + 1]));
            worst_by_phase[phase]   = std::max(worst_by_phase[phase], d);
            worst                   = std::max(worst, d);
        }
        const auto seen = static_cast<std::size_t>(
            std::count_if(worst_by_phase.begin(), worst_by_phase.end(), [](double w) { return w >= 0.0; }));
        // Counts as unsigned: newlib-nano's printf, on the bare-metal legs, has no %zu. `Phases` goes
        // through a named count: where std::size_t is unsigned, a cast of the argument itself is one
        // to its own type, which the warning set refuses.
        const std::size_t phases = Phases;
        std::printf("[ measured ] cross-validation %s, async L = %u: worst |diff| %.3e (%.1f dB), %u of %u phases\n",
                    up ? "up" : "down", static_cast<unsigned>(phases), worst, 20.0 * std::log10(worst + 1e-18),
                    static_cast<unsigned>(seen), static_cast<unsigned>(l));
        return {worst, seen};
    }

    // SampleRateTap's tolerances (3e-5 down, 8e-5 up, at 0.9 of full scale) and its measured floors (1.2e-5 and
    // 3.1e-5), the same at 512 and 1024 phases: the one deliberate difference between the machines, bridge's
    // per-branch normalisation, is larger than the async table's interpolation residual.
    // @relation(CAT-BRIDGE-007, scope=function)
    TEST(bridge_cross_validation, DownAgreesWithTheAsyncResampler) {
        const agreement a512  = cross_validate<catenae::ratio_t<147, 160>, 512>();
        const agreement a1024 = cross_validate<catenae::ratio_t<147, 160>, 1024>();
        EXPECT_EQ(a512.phases, 147u);
        EXPECT_EQ(a1024.phases, 147u);
        EXPECT_LT(a512.worst, 3e-5);
        EXPECT_LT(a1024.worst, 3e-5);
    }

    // @relation(CAT-BRIDGE-007, scope=function)
    TEST(bridge_cross_validation, UpAgreesWithTheAsyncResampler) {
        const agreement a512  = cross_validate<catenae::ratio_t<160, 147>, 512>();
        const agreement a1024 = cross_validate<catenae::ratio_t<160, 147>, 1024>();
        EXPECT_EQ(a512.phases, 160u);
        EXPECT_EQ(a1024.phases, 160u);
        EXPECT_LT(a512.worst, 8e-5);
        EXPECT_LT(a1024.worst, 8e-5);
    }

} // namespace
