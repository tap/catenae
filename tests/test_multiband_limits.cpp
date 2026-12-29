/// @file test_multiband_limits.cpp
/// @brief The multiband's limits, measured and held against exact arithmetic: the input beside one
/// nulls where its crossovers turn the phase by half a turn, and a dry gain inside each band does not;
/// bands that are not aligned sum as they arrive; and the chain written out checks the total of the
/// channels alone (include/catenae/multiband.h).
//
// Copyright 2026 Timothy Place
//
// Every figure is of a linear chain's impulse response, and each is held against the response the
// crossover's bands have in exact arithmetic (crossover_support.h's closed form, of the `g` words of
// the design that runs), so a measured number here is a theoretical one that the stage meets.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/crossover.h"
#include "catenae/delay.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae/stage.h"
#include "crossover_support.h"
#include "each_band_support.h"
#include "multiband_support.h"

namespace {

    using catenae::band_sum;
    using catenae::crossover;
    using catenae::delay;
    using catenae::each_band;
    using catenae::gain;
    using catenae::multiband_of;
    using catenae::redesign;
    using catenae::operator|;
    using crossover_support::closed_form;
    using crossover_support::complex_long;
    using crossover_support::decibels;
    using each_band_support::alike;
    using each_band_support::channels;
    using each_band_support::crossed;
    using each_band_support::impulse;
    using each_band_support::level;
    using each_band_support::noise;
    using each_band_support::response;
    using each_band_support::run;
    using each_band_support::run_stage;
    using each_band_support::same_bits;
    using multiband_support::bands_at;
    using multiband_support::cycles;
    using multiband_support::dry_beside;
    using multiband_support::extremes;
    using multiband_support::follows;
    using multiband_support::later_by;
    using multiband_support::plain;
    using multiband_support::response_frames;
    using multiband_support::with_dry;

    /// How far a double chain's response may stand from exact arithmetic's, of a magnitude near 1: an
    /// impulse of 4,096 frames through sections whose lowest corner is 125 Hz, and its transform.
    constexpr double k_rounding = 1.0e-9;

    template <std::size_t Bands, std::size_t Order>
    using split_of = crossover<double, 1, Bands, Order, redesign::steps>;

    /// Half the input beside the sum of an all-pass.
    complex_long half_beside(const closed_form& bands, double hz) {
        return complex_long(0.5L) + 0.5L * bands.sum(cycles(hz));
    }

    /// Where the bands' sum has turned the phase by an odd count of half turns, in exact arithmetic: 120
    /// points to the octave from 20 Hz to 20 kHz, each change of sign of the imaginary part where the
    /// real part is negative halved to its place.
    std::vector<double> half_turns(const closed_form& bands) {
        const auto          below  = [&](double hz) { return bands.sum(cycles(hz)).imag() < 0.0L; };
        const auto          behind = [&](double hz) { return bands.sum(cycles(hz)).real() < 0.0L; };
        std::vector<double> found;
        double              last = 20.0;
        for (int k = 1; last < 20000.0; ++k) {
            const double here = 20.0 * std::exp2(static_cast<double>(k) / 120.0);
            if (behind(here) && behind(last) && below(here) != below(last)) {
                const bool side = below(last);
                double     low  = last;
                double     high = here;
                for (int i = 0; i < 48; ++i) {
                    const double mid                  = 0.5 * (low + high);
                    (below(mid) == side ? low : high) = mid;
                }
                found.push_back(0.5 * (low + high));
            }
            last = here;
        }
        return found;
    }

    /// Unity bands with half the input beside them: a null at each of `quoted`, in hertz, and the response
    /// exact arithmetic has everywhere.
    template <std::size_t Bands, std::size_t Order>
    void nulls(double lowest, double ratio, const std::vector<double>& quoted) {
        SCOPED_TRACE(::testing::Message() << Bands << " bands, order " << Order << ", from " << lowest << " Hz");
        const auto                x = crossed<split_of<Bands, Order>>(lowest, ratio);
        const closed_form         bands(x.design());
        const std::vector<double> both =
            impulse(dry_beside<double, 1>(alike(x, level<double, 1>(1.0)), 0.5, 0.5), response_frames);
        follows(both, [&](double hz) { return half_beside(bands, hz); }, k_rounding);

        const std::vector<double> found = half_turns(bands);
        // An order's sum turns the phase by Order / 4 turns a crossover, half a turn an odd count of times.
        EXPECT_EQ(found.size(), (Bands - 1) * Order / 4);
        ASSERT_EQ(found.size(), quoted.size());
        std::printf("[ multiband ] half the input beside %d unity bands at LR%d: nulls at", static_cast<int>(Bands),
                    static_cast<int>(Order));
        double shallowest = -1.0e9;
        for (std::size_t i = 0; i < found.size(); ++i) {
            const double db = decibels(std::abs(response(both, found[i])));
            shallowest      = db > shallowest ? db : shallowest;
            std::printf("%s %.0f", i == 0 ? "" : ",", found[i]);
            EXPECT_NEAR(found[i], quoted[i], 0.5);
        }
        std::printf(" Hz, the shallowest %.1f dB; at the crossovers", shallowest);
        double hz = lowest;
        for (std::size_t i = 0; i + 1 < Bands; ++i) {
            std::printf("%s %.2f dB", i == 0 ? "" : ",", decibels(std::abs(response(both, hz))));
            hz *= ratio;
        }
        std::printf("\n");
        EXPECT_LT(shallowest, -200.0);
    }

    // The null is at the crossover at LR4 with two bands alone. At LR8 a crossover is a whole turn, and the
    // nulls stand either side of it; crossovers near one another turn the phase at each other's.
    //
    // @relation(CAT-MULTIBAND-008, scope=function)
    TEST(multiband_limits, TheInputBesideItNullsWhereThePhaseIsHalfATurn) {
        nulls<2, 4>(1000.0, 2.0, {1000.0});
        nulls<2, 8>(1000.0, 2.0, {569.0, 1753.0});
        nulls<3, 4>(250.0, 16.0, {236.0, 4226.0});
        nulls<3, 8>(250.0, 16.0, {135.0, 387.0, 2616.0, 7027.0});
        nulls<3, 4>(1000.0, 2.0, {686.0, 2898.0});
        nulls<3, 8>(1000.0, 2.0, {395.0, 1042.0, 1919.0, 4924.0});
    }

    // In float the words of the crossover are a float's, so its corner stands a last bit from 1 kHz, and the
    // samples are rounded: 24 bits leave some 130 dB.
    //
    // @relation(CAT-MULTIBAND-008, scope=function)
    TEST(multiband_limits, AndInFloatToAFloatsDigits) {
        const auto   x  = crossed<crossover<float, 1, 2, 4, redesign::steps>>(1000.0);
        const auto   h  = impulse(dry_beside<float, 1>(alike(x, level<float, 1>(1.0)), 0.5, 0.5), response_frames);
        const double db = decibels(std::abs(response(h, 1000.0)));
        std::printf("[ multiband ] the same of 2 bands at LR4 in float: %.1f dB at 1 kHz\n", db);
        EXPECT_LT(db, -110.0);
        EXPECT_GT(decibels(std::abs(response(h, 100.0))), -0.1);
    }

    /// Bands at `gains`, half dry, both ways, each held against exact arithmetic: the input beside the
    /// multiband is at least 10 dB under the quietest band's own blend somewhere, and a dry gain inside
    /// each band never is under it.
    template <std::size_t Order, typename... G>
    void both_ways(double lowest, double ratio, const char* what, G... gains) {
        constexpr std::size_t       n = sizeof...(G);
        const std::array<double, n> g = {{gains...}};
        const auto                  x = crossed<split_of<n, Order>>(lowest, ratio);
        const closed_form           exact(x.design());
        const auto                  weighted = [&](double hz, double dry, double wet) -> complex_long {
            const std::vector<complex_long> bands = bands_at(exact, hz);
            complex_long                    sum(0.0L);
            for (std::size_t b = 0; b < n; ++b) {
                sum += static_cast<long double>(dry + wet * g[b]) * bands[b];
            }
            return sum;
        };
        const extremes beside = follows(
            impulse(dry_beside<double, 1>(multiband_of(x, level<double, 1>(gains)...), 0.5, 0.5), response_frames),
            [&](double hz) { return complex_long(0.5L) + weighted(hz, 0.0, 0.5); }, k_rounding);
        const extremes inside = follows(
            impulse(multiband_of(x, with_dry<double, 1>(level<double, 1>(gains), 0.5, 0.5)...), response_frames),
            [&](double hz) { return weighted(hz, 0.5, 0.5); }, k_rounding);
        std::printf("[ multiband ] half dry, %s: the input beside it from %.1f dB (%.0f Hz), a dry gain inside each "
                    "band from %.6f dB to %.6f dB\n",
                    what, beside.least, beside.at, inside.least, inside.most);
        double quietest = g[0];
        for (const double each : g) {
            quietest = each < quietest ? each : quietest;
        }
        const double floor = decibels(0.5 + 0.5 * quietest);
        EXPECT_LT(beside.least, floor - 10.0);
        EXPECT_GT(inside.least, floor - 1.0e-6);
        EXPECT_LT(inside.most, 1.0e-6);
    }

    // @relation(CAT-MULTIBAND-008, scope=function)
    TEST(multiband_limits, ADryGainInsideEachBandDoesNot) {
        both_ways<4>(1000.0, 2.0, "2 unity bands at LR4, 1 kHz", 1.0, 1.0);
        both_ways<4>(250.0, 16.0, "3 unity bands at LR4, 250 Hz and 4 kHz", 1.0, 1.0, 1.0);
        both_ways<4>(125.0, 8.0, "4 unity bands at LR4, 125 Hz, 1 and 8 kHz", 1.0, 1.0, 1.0, 1.0);
        both_ways<8>(250.0, 16.0, "3 unity bands at LR8, 250 Hz and 4 kHz", 1.0, 1.0, 1.0);
        both_ways<4>(250.0, 16.0, "3 bands at -12, 0 and -6 dB at LR4, 250 Hz and 4 kHz", 0.25, 1.0, 0.5);
    }

    // Beside a stage that is late, `parallel` holds the dry arm back inside the band, so the sum is flat
    // there too.
    //
    // @relation(CAT-MULTIBAND-008, scope=function)
    TEST(multiband_limits, TheDryArmInsideABandWaitsForALateStage) {
        const auto late = with_dry<double, 1>(delay<double, 1, 48>{}, 0.5, 0.5);
        static_assert(decltype(late)::has_exact_latency && decltype(late)::exact_latency.up == 48, "aligned by type");
        const auto        x = crossed<split_of<2, 4>>(1000.0);
        const closed_form exact(x.design());
        const extremes    e = follows(
            impulse(multiband_of(x, late, late), response_frames),
            [&](double hz) { return exact.sum(cycles(hz)) * later_by(48.0, hz); }, k_rounding);
        EXPECT_GT(e.least, -1.0e-6);
        EXPECT_LT(e.most, 1.0e-6);
    }

    // A stage 48 frames late in the middle one of three bands. By type the others wait, and the sum is the
    // unity multiband's, 48 frames later, bit for bit. By the caller with no delay placed the bands no
    // longer meet, and the sum has notches; with the library's delay placed in the
    // others it is the aligned one again, bit for bit.
    //
    // @relation(CAT-MULTIBAND-009, scope=function)
    TEST(multiband_limits, BandsNotAlignedSumAsTheyArrive) {
        const auto                x    = crossed<split_of<3, 4>>(200.0, 20.0);
        const auto                u    = level<double, 1>(1.0);
        const auto                late = delay<double, 1, 48>{};
        const std::vector<double> in   = noise<double>(1000, 1);
        const std::vector<double> want = each_band_support::later(run(alike(x, u), in, 111), 1, 48);
        EXPECT_TRUE(same_bits(run(multiband_of(x, u, late, u), in, 111), want));
        EXPECT_TRUE(same_bits(run(multiband_of<catenae::align::by_caller>(x, late, late, late), in, 111), want));

        const auto apart = multiband_of<catenae::align::by_caller>(x, u, late, u);
        EXPECT_FALSE(same_bits(run(apart, in, 111), want));
        const closed_form exact(x.design());
        const extremes    e = follows(
            impulse(apart, response_frames),
            [&](double hz) {
                const std::vector<complex_long> bands = bands_at(exact, hz);
                return bands[0] + bands[2] + bands[1] * later_by(48.0, hz);
            },
            k_rounding);
        std::printf("[ multiband ] 48 frames unplaced in the middle of 3 bands, 200 Hz and 4 kHz: the sum's least "
                    "gain %.2f dB, at %.0f Hz\n",
                    e.least, e.at);
        EXPECT_NEAR(e.least, -12.4, 0.05);
    }

    // Bands of 1, 2 and 3 channels join a stereo crossover of three, 6 channels each side. The chain written
    // out runs, each stage over channels that are not one band's; the alias and the maker refuse it.
    //
    // @relation(CAT-MULTIBAND-010, scope=function)
    TEST(multiband_limits, TheChainWrittenOutChecksTheTotalAlone) {
        using split      = crossover<float, 2, 3, 4, redesign::steps>;
        using one        = gain<float, 1>;
        using two        = gain<float, 2>;
        using three      = gain<float, 3>;
        const auto x     = crossed<split>();
        const auto wrong = x | each_band{level<float, 1>(0.5), level<float, 2>(1.0), level<float, 3>(2.0)};
        const auto out   = wrong | band_sum<float, 2, 3>{};
        static_assert(std::is_same<plain<decltype(out)>,
                                   catenae::chain<split, each_band<one, two, three>, band_sum<float, 2, 3>>>::value,
                      "it is formed");
        static_assert(catenae::detail::refusal_of<catenae::align::by_type, split, one, two, three>()
                          == catenae::detail::multiband_refusal::reads,
                      "where a multiband of the same is refused");
        const std::vector<float> in    = noise<float>(300, 2);
        const std::vector<float> bands = run_stage(x, in, 300);
        const std::vector<float> got   = run(wrong, in, 300);
        // Band 0's left channel alone is halved; the middle stage has band 0's right and band 1's left.
        const std::array<double, 6> gains = {{0.5, 1.0, 1.0, 2.0, 2.0, 2.0}};
        for (std::size_t c = 0; c < gains.size(); ++c) {
            EXPECT_TRUE(
                same_bits(channels(got, 6, c, 1), run_stage(level<float, 1>(gains[c]), channels(bands, 6, c, 1), 300)))
                << c;
        }
    }

} // namespace
