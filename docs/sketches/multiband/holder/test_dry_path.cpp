// Copyright 2026 Timothy Place

/// @file test_dry_path.cpp
/// @brief A dry signal beside a multiband, three ways, measured: the input beside it nulls where the
/// crossovers' all-passes together turn the phase by an odd count of half turns; a dry gain inside
/// each band, and the unprocessed bands' sum, do not.
///
/// Throwaway (docs/sketches/multiband). The responses are of an impulse of 8,192 frames in double.

#include <algorithm>
#include <cstdio>

#include <gtest/gtest.h>

#include "dry_path.h"

namespace {

    using holder_test::count;
    using holder_test::decibels;
    using holder_test::impulse;
    using holder_test::level;
    using holder_test::response;
    using sketch::crossover;
    using sketch::multiband_of;
    using sketch::redesign;

    constexpr std::size_t k_frames = 8192;

    struct extremes {
        double least; ///< dB
        double at;    ///< its frequency
        double most;  ///< dB
    };

    /// The least and the most of a chain's magnitude over 24 points to the octave from 20 Hz, 1 kHz among them.
    template <typename C>
    extremes over(const C& c) {
        const auto h = impulse(c, k_frames);
        extremes   e{1.0e9, 0.0, -1.0e9};
        for (int k = -135; k <= 107; ++k) {
            const double hz = 1000.0 * std::exp2(static_cast<double>(k) / 24.0);
            const double db = decibels(std::abs(response(h, hz)));
            if (db < e.least) {
                e.least = db;
                e.at    = hz;
            }
            e.most = std::max(e.most, db);
        }
        return e;
    }

    void say(const char* what, std::size_t bands, const extremes& e) {
        std::printf("[ holder ] %lu bands, %-46s from %11.6f dB (%6.0f Hz) to %9.6f dB\n", count(bands), what, e.least,
                    e.at, e.most);
    }

    // Two bands at 1 kHz, LR4, unity gains, half dry: the one crossover turns the phase by half a turn
    // where it crosses, and there the two arms cancel.
    TEST(dry_path, TheInputBesideAMultibandNulls) {
        using split       = crossover<double, 1, 2, 4, redesign::steps>;
        const auto   x    = holder_test::crossed<split>(1000.0);
        const auto   u    = level<double, 1>(1.0);
        const auto   h    = impulse(holder_test::dry_beside<double, 1>(multiband_of(x, u, u), 0.5, 0.5), k_frames);
        const double null = decibels(std::abs(response(h, 1000.0)));
        std::printf("[ holder ] 2 bands LR4 at 1 kHz, unity gains, half the input beside it: %.1f dB at 1 kHz\n", null);
        EXPECT_LT(null, -60.0);
        // In float, whose crossover's words are a float's.
        const auto   xf    = holder_test::crossed<crossover<float, 1, 2, 4, redesign::steps>>(1000.0);
        const auto   uf    = level<float, 1>(1.0);
        const auto   hf    = impulse(holder_test::dry_beside<float, 1>(multiband_of(xf, uf, uf), 0.5, 0.5), k_frames);
        const double nullf = decibels(std::abs(response(hf, 1000.0)));
        std::printf("[ holder ] the same in float: %.1f dB at 1 kHz\n", nullf);
        EXPECT_LT(nullf, -60.0);
    }

    /// Where a multiband's phase is an odd count of half turns, by its own response: 120 points to the
    /// octave from 20 Hz to 20 kHz, and each change of sign of its imaginary part where the real part is
    /// negative halved to its place.
    std::vector<double> half_turns(const std::vector<double>& h) {
        std::vector<double> found;
        const auto          at   = [](int k) { return 20.0 * std::exp2(static_cast<double>(k) / 120.0); };
        auto                last = response(h, at(0));
        for (int k = 1; at(k) < 20000.0; ++k) {
            const auto here = response(h, at(k));
            if (here.real() < 0.0 && last.real() < 0.0 && (here.imag() < 0.0) != (last.imag() < 0.0)) {
                double low  = at(k - 1);
                double high = at(k);
                for (int i = 0; i < 40; ++i) {
                    const double mid                                                      = 0.5 * (low + high);
                    ((response(h, mid).imag() < 0.0) == (last.imag() < 0.0) ? low : high) = mid;
                }
                found.push_back(0.5 * (low + high));
            }
            last = here;
        }
        return found;
    }

    /// Unity bands with half the input beside them: a null at each frequency where the phase is an odd
    /// count of half turns and nowhere else, and what is heard at each crossover, null or not.
    template <std::size_t Bands, std::size_t Order>
    void nulls(double lowest, double ratio, double deepest_at_a_crossover, double least_at_a_crossover) {
        using split      = crossover<double, 1, Bands, Order, redesign::steps>;
        const auto x     = holder_test::crossed<split>(lowest, ratio);
        const auto mb    = holder_test::alike(x, level<double, 1>(1.0));
        const auto alone = impulse(mb, k_frames);
        const auto both  = impulse(holder_test::dry_beside<double, 1>(mb, 0.5, 0.5), k_frames);
        std::printf("[ holder ] the input beside %lu unity bands at LR%lu: at the crossovers", count(Bands),
                    count(Order));
        double hz = lowest;
        for (std::size_t i = 0; i + 1 < Bands; ++i, hz *= ratio) {
            const double db = decibels(std::abs(response(both, hz)));
            std::printf("%s %.0f Hz %.2f dB", i == 0 ? "" : ",", hz, db);
            EXPECT_LT(db, deepest_at_a_crossover);
            EXPECT_GT(db, least_at_a_crossover);
        }
        const auto found = half_turns(alone);
        std::printf("; nulls at");
        double shallowest = -1.0e9;
        for (std::size_t i = 0; i < found.size(); ++i) {
            const double db = decibels(std::abs(response(both, found[i])));
            shallowest      = std::max(shallowest, db);
            std::printf("%s %.0f Hz", i == 0 ? "" : ",", found[i]);
        }
        std::printf(", each below %.0f dB\n", 10.0 * std::ceil(shallowest / 10.0));
        // An order's sum turns the phase by Order / 4 turns a crossover, half a turn an odd count of times.
        EXPECT_EQ(found.size(), (Bands - 1) * Order / 4);
        EXPECT_LT(shallowest, -60.0);
        // Nowhere else: away from those by a sixth of an octave the two arms are 40 dB from cancelling at most.
        for (int k = -135; k <= 107; ++k) {
            const double f    = 1000.0 * std::exp2(static_cast<double>(k) / 24.0);
            bool         near = false;
            for (const double n : found) {
                near = near || std::abs(std::log2(f / n)) < 1.0 / 6.0;
            }
            if (!near) {
                EXPECT_GT(decibels(std::abs(response(both, f))), -40.0) << f;
            }
        }
    }

    // The null is at the crossover at LR4 with two bands. At LR8 the crossover is a whole turn and the nulls
    // are either side of it, and crossovers near one another turn the phase at each other's.
    TEST(dry_path, TheNullsAreWhereThePhaseIsHalfATurn) {
        nulls<2, 4>(1000.0, 2.0, -200.0, -1.0e9);
        nulls<2, 8>(1000.0, 2.0, 0.001, -0.01);
        nulls<3, 4>(250.0, 16.0, -20.0, -25.0);
        nulls<3, 8>(250.0, 16.0, 0.001, -0.2);
        nulls<3, 4>(1000.0, 2.0, -3.0, -4.0);
        nulls<3, 8>(1000.0, 2.0, 0.001, -20.0);
    }

    /// Bands as `gains`, half dry, the three ways; every band's blend is 0.5 + 0.5 g.
    template <std::size_t Order, std::size_t Bands, std::size_t... I>
    void three_ways(const std::array<double, Bands>& gains, double lowest, double ratio, const char* what,
                    std::index_sequence<I...>) {
        using split  = crossover<double, 1, Bands, Order, redesign::steps>;
        const auto x = holder_test::crossed<split>(lowest, ratio);
        const auto naive =
            over(holder_test::dry_beside<double, 1>(multiband_of(x, level<double, 1>(gains[I])...), 0.5, 0.5));
        const auto each =
            over(multiband_of(x, holder_test::with_dry<double, 1>(level<double, 1>(gains[I]), 0.5, 0.5)...));
        const auto sums = over(holder_test::dry_bands_sum<double, 1>(x, 0.5, 0.5, level<double, 1>(gains[I])...));
        std::printf("[ holder ] half dry, %s\n", what);
        say("the input beside the multiband", Bands, naive);
        say("a dry gain inside each band", Bands, each);
        say("the unprocessed bands' sum", Bands, sums);
        const auto   lowest_gain = *std::min_element(gains.begin(), gains.end());
        const double floor       = decibels(0.5 + 0.5 * lowest_gain);
        EXPECT_LT(naive.least, floor - 10.0);
        // Neither passes the quietest band's own blend, and at unity both are flat.
        EXPECT_GT(each.least, floor - 0.001);
        EXPECT_GT(sums.least, floor - 0.001);
        EXPECT_LT(each.most, 0.001);
        EXPECT_NEAR(each.least, sums.least, 1.0e-9);
        EXPECT_NEAR(each.most, sums.most, 1.0e-9);
    }

    TEST(dry_path, InsideEachBandItDoesNot) {
        three_ways<4, 2>({{1.0, 1.0}}, 1000.0, 2.0, "unity bands, a crossover at 1 kHz", std::make_index_sequence<2>{});
        three_ways<4, 3>({{1.0, 1.0, 1.0}}, 250.0, 16.0, "unity bands, crossovers at 250 Hz and 4 kHz",
                         std::make_index_sequence<3>{});
        three_ways<4, 4>({{1.0, 1.0, 1.0, 1.0}}, 125.0, 8.0, "unity bands, crossovers at 125 Hz, 1 and 8 kHz",
                         std::make_index_sequence<4>{});
        three_ways<8, 3>({{1.0, 1.0, 1.0}}, 250.0, 16.0, "unity bands at LR8, crossovers at 250 Hz and 4 kHz",
                         std::make_index_sequence<3>{});
        three_ways<4, 3>({{0.25, 1.0, 0.5}}, 250.0, 16.0, "bands at -12, 0 and -6 dB, crossovers at 250 Hz and 4 kHz",
                         std::make_index_sequence<3>{});
    }

    // The same bits in stereo float by the two right ways is not asked: they add in another order. The
    // stage in a band is heard late by nothing where the dry arm waits for it.
    TEST(dry_path, TheDryArmWaitsForALateStage) {
        const auto late = holder_test::with_dry<double, 1>(catenae::delay<double, 1, 48>{}, 0.5, 0.5);
        static_assert(decltype(late)::has_exact_latency && decltype(late)::exact_latency.up == 48, "aligned by type");
        const auto x = holder_test::crossed<crossover<double, 1, 2, 4, redesign::steps>>(1000.0);
        const auto e = over(multiband_of(x, late, late));
        say("a dry gain beside a stage 48 frames late", 2, e);
        EXPECT_GT(e.least, -0.001);
        EXPECT_LT(e.most, 0.001);
    }

} // namespace
