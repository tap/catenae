// Copyright 2026 Timothy Place

/// @file test_multiband_compressor.cpp
/// @brief catedyn's stages in the bands: compressors of three and four bands on catedyn's own table
/// designs, the harness over them, each band on its own curve, three of one type found by a name, a tone
/// at a crossover, a look-ahead limiter in one band that the holder aligns, and a dry gain beside each.
///
/// Throwaway (docs/sketches/multiband). Built where catedyn is beside this repository (CMakeLists.txt),
/// its headers and its designers compiled against this checkout.

#include <algorithm>
#include <cstdio>

#include <gtest/gtest.h>

#include "catedyn/compressor.h"
#include "catedyn/gate.h"
#include "catedyn/limiter.h"
#include "catenae/named.h"
#include "catenae_test/harness.h"
#include "dry_path.h"
#include "dynamics_tables.h"
#include "gate_tables.h"
#include "multiband_support.h"

namespace {

    using catedyn::compressor;
    using catedyn::compressor_spec;
    using catedyn::limiter;
    using catenae::name;
    using catenae::operator|;
    using holder_test::alike;
    using holder_test::count;
    using holder_test::crossed;
    using holder_test::decibels;
    using holder_test::impulse;
    using holder_test::level;
    using holder_test::noise;
    using holder_test::response;
    using holder_test::run;
    using holder_test::same_bits;
    using sketch::crossover;
    using sketch::multiband_of;
    using sketch::redesign;

    struct low;
    struct mid;
    struct high;

    template <typename Chain>
    void generic(const Chain& chain) {
        EXPECT_TRUE(catenae_test::reset_ignores_storage(chain));
        EXPECT_TRUE(catenae_test::counts_are_exact(chain));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(chain, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(chain));
    }

    // Whole multiband compressors through the generic harness: three and four bands of the bus design,
    // either form, and one with a look-ahead limiter in its middle band.
    TEST(multiband_compressor, PassesTheGenericHarness) {
        const compressor<float, 2> comp{example::bus_design};
        generic(alike(crossed<crossover<float, 2, 3, 4, redesign::steps>>(200.0, 10.0), comp));
        generic(alike(crossed<crossover<float, 2, 3, 4, redesign::ramps>>(200.0, 10.0), comp));
        generic(alike(crossed<crossover<float, 2, 4, 4, redesign::steps>>(120.0, 8.0), comp));
        generic(alike(crossed<crossover<float, 2, 4, 4, redesign::ramps>>(120.0, 8.0), comp));
        generic(multiband_of(crossed<crossover<float, 2, 3, 4, redesign::steps>>(200.0, 10.0), comp,
                             limiter<float, 2, 48>{example::ceiling_design}, comp));
        const compressor<float, 1> mono{example::bus_design};
        generic(alike(crossed<crossover<float, 1, 3, 4, redesign::steps>>(200.0, 10.0), mono));
        // In double, and at LR8.
        const auto wide = compressor<double, 2>::from_spec(compressor_spec{}).value();
        generic(alike(crossed<crossover<double, 2, 3, 8, redesign::steps>>(200.0, 10.0), wide));
        generic(alike(crossed<crossover<double, 2, 4, 4, redesign::ramps>>(120.0, 8.0), wide));
        // Another stage in one band: a gate in the lowest, whose latency is 0 and exact.
        generic(multiband_of(crossed<crossover<float, 2, 3, 4, redesign::steps>>(200.0, 10.0),
                             catedyn::gate<float, 2>{example::gate_f32}, comp, comp));
    }

    /// A library's own alias over a count of bands, steps by default: the type of catenae's `multiband` of
    /// one compressor a band.
    template <typename Crossover, typename Stage, typename Bands>
    struct multiband_like;
    template <typename Crossover, typename Stage, std::size_t... I>
    struct multiband_like<Crossover, Stage, std::index_sequence<I...>> {
        using type = sketch::multiband<Crossover, holder_test::repeated<Stage, I>...>;
    };
    template <typename S, std::size_t Ch, std::size_t Bands, std::size_t Order = 4, redesign Form = redesign::steps>
    using multiband_compressor = typename multiband_like<crossover<S, Ch, Bands, Order, Form>, compressor<S, Ch>,
                                                         std::make_index_sequence<Bands>>::type;

    TEST(multiband_compressor, ALibrarysOwnAliasNamesIt) {
        const auto mb =
            alike(crossed<crossover<float, 2, 5, 4, redesign::steps>>(), compressor<float, 2>{example::bus_design});
        static_assert(std::is_same<decltype(mb), const multiband_compressor<float, 2, 5>>::value, "the chain's type");
        SUCCEED();
    }

    // A static multiband compressor of tables is a constant.
    TEST(multiband_compressor, IsAConstantWhereItsPartsAre) {
        using split = crossover<float, 2, 2, 4, redesign::steps>;
        static constexpr auto rom =
            multiband_of(split{split::design_type::from_table({0.0655f}, {4.0f, 0.5f, 100, 50, 0.0f})},
                         compressor<float, 2>{example::bus_design}, compressor<float, 2>{example::bus_design});
        const auto in = noise<float>(300, 2);
        EXPECT_EQ(run(rom, in, 300).size(), in.size());
    }

    // A hard knee, 1 ms and 50 ms, no make-up.
    compressor<float, 2> squash(double threshold_db) {
        return compressor<float, 2>::from_spec(compressor_spec{}
                                                   .with_threshold_db(threshold_db)
                                                   .with_attack_frames(48.0)
                                                   .with_release_frames(2400.0))
            .value();
    }

    /// A stereo tone of peak 0.5, `frames` of it.
    std::vector<float> tone(double hz, std::size_t frames) {
        std::vector<float> in(2 * frames);
        for (std::size_t f = 0; f < frames; ++f) {
            in[2 * f] = in[2 * f + 1] = static_cast<float>(
                0.5 * std::sin(6.283185307179586 * hz / holder_test::k_rate * static_cast<double>(f)));
        }
        return in;
    }

    double gain_db(const std::vector<float>& in, const std::vector<float>& out) {
        double a = 0.0;
        double b = 0.0;
        for (std::size_t i = in.size() / 2; i < in.size(); ++i) {
            a += static_cast<double>(in[i]) * static_cast<double>(in[i]);
            b += static_cast<double>(out[i]) * static_cast<double>(out[i]);
        }
        return 10.0 * std::log10(b / a);
    }

    // A tone well inside a band is reduced as that band's compressor alone reduces it, whatever the
    // others' thresholds: the compressor alone and not its static curve is the measure, because the
    // detector lets go between the peaks of a slow tone. Three compressors of one type, each reached by
    // its name through the chain and the holder.
    TEST(multiband_compressor, EachBandActsAloneAndIsFoundByItsName) {
        const auto x  = crossed<crossover<float, 2, 3, 4, redesign::steps>>(200.0, 20.0);
        auto       mb = multiband_of(x, name<low>(squash(0.0)), name<mid>(squash(0.0)), name<high>(squash(0.0)));
        catenae::apply_design<low>(catenae::stage<1>(mb), squash(-30.0).design());
        catenae::apply_design<mid>(catenae::stage<1>(mb), squash(-22.0).design());
        catenae::apply_design<high>(catenae::stage<1>(mb), squash(-14.0).design());
        const double peak = decibels(0.5);
        const struct {
            const char* band;
            double      hz;
            double      threshold;
        } rows[] = {{"low", 40.0, -30.0}, {"mid", 900.0, -22.0}, {"high", 14000.0, -14.0}};
        for (const auto& r : rows) {
            const auto   in    = tone(r.hz, 24000);
            const double got   = gain_db(in, run(mb, in, 480));
            const double alone = gain_db(in, holder_test::run_stage(squash(r.threshold), in, 480));
            const double curve = (r.threshold - peak) * 0.75; // a ratio of 4
            std::printf(
                "[ holder ] 3-band compressor, a tone at %5.0f Hz in the %-4s band (threshold %.0f dB): %.2f dB, that compressor alone %.2f dB, its static curve %.2f dB\n",
                r.hz, r.band, r.threshold, got, alone, curve);
            // What is left is the tone through the neighbours, which do not reduce it: at 900 Hz each skirt
            // passes 1 / (1 + 4.5^4) = 0.0024 beside the band's 0.25, 0.17 dB for the two at most.
            EXPECT_NEAR(got, alone, 0.2) << r.hz;
        }

        // The band's reduction in its state, for a meter a band: the driven band's alone.
        using chain_t         = decltype(mb);
        using bands_t         = std::remove_reference_t<decltype(catenae::stage<1>(mb))>;
        auto               m  = std::make_unique<catenae::memory_of<chain_t>>();
        const auto         in = tone(900.0, 24000);
        std::vector<float> out(in.size());
        mb.reset(m->state);
        EXPECT_EQ(mb.process(*m, catenae::span<const float>(in), catenae::span<float>(out)), 24000u);
        const auto& held = chain_t::stage_state<1>(m->state);
        EXPECT_GT(bands_t::stage_state<mid>(held).reduced, 1.0f); // nepers: 12 dB is 1.38
        EXPECT_LT(bands_t::stage_state<low>(held).reduced, 0.1f);
        EXPECT_LT(bands_t::stage_state<high>(held).reduced, 0.1f);
    }

    // A tone at a crossover: each side hears it 6 dB down, so two compressors alike reduce it less than either
    // would alone. Above a hard knee, shares a and 1 - a leave a^(1/r) + (1 - a)^(1/r) of what one leaves, at
    // most 2^(1 - 1/r) at a half: 4.5 dB at a ratio of 4. The detector reads samples, and at 4 kHz, 12 of them a
    // cycle, a band whose filter moved the tone's phase may show it a peak as much as 0.3 dB lower.
    template <std::size_t Order>
    void at_a_crossover() {
        const auto x    = crossed<crossover<float, 2, 3, Order, redesign::steps>>(200.0, 20.0);
        const auto comp = squash(-22.0);
        const auto mb   = alike(x, comp);
        for (const int at : {120, 200, 900, 2500, 4000}) {
            const double hz    = at;
            const auto   in    = tone(hz, 24000);
            const double got   = gain_db(in, run(mb, in, 480));
            const double alone = gain_db(in, holder_test::run_stage(comp, in, 480));
            std::printf(
                "[ holder ] 3 compressors alike (-22 dB, 4:1), LR%lu at 200 Hz and 4 kHz, a tone at %4.0f Hz: %6.2f dB, one alone "
                "%6.2f dB, %.2f dB less\n",
                count(Order), hz, got, alone, got - alone);
            const double most = decibels(std::pow(2.0, 0.75));
            EXPECT_LT(got - alone, most + 0.3) << hz;
            if (at == 200 || at == 4000) {
                EXPECT_GT(got - alone, most - 0.3) << hz;
            }
        }
    }

    TEST(multiband_compressor, AToneAtACrossoverIsReducedLess) {
        at_a_crossover<4>();
        at_a_crossover<8>();
    }

    // The limiter at work, 4 times full scale into its band: the multiband is that limiter alone on the middle
    // band, and the other two bands as they were 48 frames before, bit for bit.
    TEST(multiband_compressor, ALimiterAtWorkInABandIsThatLimiterAlone) {
        const auto x    = crossed<crossover<float, 2, 3, 4, redesign::steps>>(200.0, 20.0);
        const auto u    = level<float, 2>(1.0);
        const auto late = limiter<float, 2, 48>{example::ceiling_design};
        auto       in   = noise<float>(3000, 2);
        for (float& v : in) {
            v *= 4.0f;
        }
        const auto bands   = holder_test::run_stage(x, in, 3000);
        const auto middle  = holder_test::channels(bands, 6, 2, 2);
        const auto limited = holder_test::run_stage(late, middle, 17);
        EXPECT_FALSE(same_bits(limited, holder_test::later(middle, 2, 48))) << "the limiter does nothing";
        const auto lowest  = holder_test::later(holder_test::channels(bands, 6, 0, 2), 2, 48);
        const auto highest = holder_test::later(holder_test::channels(bands, 6, 4, 2), 2, 48);
        auto       want    = limited;
        for (std::size_t i = 0; i < want.size(); ++i) {
            want[i] = (lowest[i] + limited[i]) + highest[i];
        }
        EXPECT_TRUE(same_bits(run(multiband_of(x, u, late, u), in, 83), want));
    }

    // A look-ahead limiter in one band of three, below its ceiling: the other two bands wait its 48
    // frames, and the sum is the multiband's, 48 frames later. By the caller, with no delay placed, the
    // bands no longer meet and the sum notches.
    TEST(multiband_compressor, ALookAheadLimiterInABandIsAligned) {
        const auto x    = crossed<crossover<float, 1, 3, 4, redesign::steps>>(200.0, 20.0);
        const auto u    = level<float, 1>(1.0);
        const auto late = limiter<float, 1, 48>{example::ceiling_design};
        const auto mb   = multiband_of(x, u, late, u);
        using bands_t   = std::remove_const_t<std::remove_reference_t<decltype(catenae::stage<1>(mb))>>;
        static_assert(bands_t::has_exact_latency && bands_t::exact_latency.up == 48, "the limiter's 48 frames");
        EXPECT_EQ(catenae::stage<1>(mb).latency().nominal, 48.0f);
        const auto in   = holder_test::noise<float>(4000, 1);
        auto       soft = in;
        for (float& v : soft) {
            v *= 0.25f; // below the ceiling in every band
        }
        EXPECT_TRUE(same_bits(run(mb, soft, 111), holder_test::later(run(multiband_of(x, u, u, u), soft, 111), 1, 48)));

        const auto apart = x | sketch::each_band_by_caller{u, late, u} | sketch::band_sum<float, 1, 3>{};
        const auto worst = [](const std::vector<double>& h) {
            double least = 1.0e9;
            for (int k = -135; k <= 107; ++k) {
                least =
                    std::min(least, decibels(std::abs(response(h, 1000.0 * std::exp2(static_cast<double>(k) / 24.0)))));
            }
            return least;
        };
        // An impulse of a quarter, below the ceiling.
        const double aligned   = worst(impulse(level<float, 1>(0.25) | mb | level<float, 1>(4.0), 8192));
        const double unaligned = worst(impulse(level<float, 1>(0.25) | apart | level<float, 1>(4.0), 8192));
        std::printf(
            "[ holder ] a 48-frame look-ahead limiter in the middle of 3 bands: the sum's least gain %.4f dB aligned, %.1f dB "
            "with no delay placed\n",
            aligned, unaligned);
        EXPECT_GT(aligned, -0.001);
        EXPECT_LT(unaligned, -10.0);
    }

    // Parallel compression inside each band: the dry gain beside the compressor. With the compressors
    // below their thresholds it is flat, where the input beside the whole multiband nulls.
    TEST(multiband_compressor, ADryGainBesideEachCompressor) {
        const auto x    = crossed<crossover<float, 1, 3, 4, redesign::steps>>(200.0, 20.0);
        const auto comp = compressor<float, 1>::from_spec(compressor_spec{}.with_threshold_db(-6.0)).value();
        const auto wet  = holder_test::with_dry<float, 1>(comp, 0.5, 0.5);
        const auto h    = impulse(level<float, 1>(0.25) | multiband_of(x, wet, wet, wet) | level<float, 1>(4.0), 8192);
        const auto n    = impulse(level<float, 1>(0.25)
                                      | holder_test::dry_beside<float, 1>(multiband_of(x, comp, comp, comp), 0.5, 0.5)
                                      | level<float, 1>(4.0),
                                  8192);
        double     inside = 1.0e9;
        double     beside = 1.0e9;
        for (int k = -135; k <= 107; ++k) {
            const double hz = 1000.0 * std::exp2(static_cast<double>(k) / 24.0);
            inside          = std::min(inside, decibels(std::abs(response(h, hz))));
            beside          = std::min(beside, decibels(std::abs(response(n, hz))));
        }
        std::printf(
            "[ holder ] 3-band compressor below its thresholds, half dry: least gain %.4f dB with a dry gain in each band, "
            "%.1f dB with the input beside it\n",
            inside, beside);
        EXPECT_GT(inside, -0.001);
        EXPECT_LT(beside, -20.0);
    }

} // namespace
