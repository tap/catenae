/// @file test_multiband.cpp
/// @brief The outside library's stages in the bands of catenae's multiband, beside catenae's gains.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/crossover.h"
#include "catenae/each_band.h"
#include "catenae/gain.h"
#include "catenae/multiband.h"
#include "catenae/named.h"
#include "catenae_test/harness.h"
#include "outside/scrub.h"
#include "outside/trim.h"

namespace {

    struct low;  ///< the lowest band's name
    struct mid;  ///< the middle band's
    struct high; ///< the highest band's

    constexpr std::size_t k_frames = 300; // more than one chunk, and no whole count of them

    using split_t  = catenae::crossover<float, 2, 3, 4, catenae::redesign::steps>;
    using level_t  = catenae::gain<float, 2>;
    using stereo_t = std::array<float, 2 * k_frames>;

    /// Three stereo bands that cross at 250 Hz and 4 kHz at 48 kHz.
    split_t three_bands() {
        const auto made = split_t::from_spec(split_t::spec_type{{250.0f / 48000.0f, 4000.0f / 48000.0f}});
        EXPECT_TRUE(made.has_value());
        return made.value();
    }

    /// Noise on [-0.5, 0.5).
    stereo_t noise() {
        stereo_t      x{};
        std::uint32_t at = 1;
        for (float& v : x) {
            at = at * 1664525u + 1013904223u;
            v  = static_cast<float>(at / 256u) / 16777216.0f - 0.5f;
        }
        return x;
    }

    /// The three bands of `in`, by the crossover alone, each its own stereo signal.
    std::array<stereo_t, 3> bands_of(const split_t& split, const stereo_t& in) {
        const auto                          alone = catenae::chain(split);
        catenae::memory_of<decltype(alone)> memory{};
        std::array<float, 6 * k_frames>     side{};
        alone.reset(memory.state);
        alone.process(memory, in, side);
        std::array<stereo_t, 3> bands{};
        for (std::size_t f = 0; f < k_frames; ++f) {
            for (std::size_t b = 0; b < bands.size(); ++b) {
                for (std::size_t c = 0; c < 2; ++c) {
                    bands[b][2 * f + c] = side[6 * f + 2 * b + c];
                }
            }
        }
        return bands;
    }

    /// One band by itself through one stage, in one call.
    template <typename Stage>
    stereo_t through(const Stage& stage, const stereo_t& in) {
        const auto                      c = catenae::chain(stage);
        catenae::memory_of<decltype(c)> memory{};
        stereo_t                        out{};
        c.reset(memory.state);
        c.process(memory, in, out);
        return out;
    }

    /// The bands' sum, from the lowest up.
    stereo_t sum_of(const stereo_t& a, const stereo_t& b, const stereo_t& c) {
        stereo_t out{};
        for (std::size_t i = 0; i < out.size(); ++i) {
            const float lower = a[i] + b[i];
            out[i]            = lower + c[i];
        }
        return out;
    }

    bool same(const stereo_t& a, const stereo_t& b) {
        return std::memcmp(a.data(), b.data(), sizeof a) == 0;
    }

    // Its stage in the middle band of three, catenae's gains either side: what comes out is each band
    // through its own stage alone, summed, bit for bit; and the type is the one written out.
    // @relation(CAT-OUTSIDE-005, CAT-MULTIBAND-001, CAT-EACH-BAND-001, scope=function)
    TEST(outside_multiband, ItsStageRunsInABandBesideCatenaes) {
        const split_t          split = three_bands();
        const level_t          bass{0.5f, 0};
        const outside::trim<2> middle{48};
        const level_t          treble{0.8f, 0};
        const auto             mb = catenae::multiband_of(split, bass, middle, treble);
        static_assert(std::is_same<std::remove_const_t<decltype(mb)>,
                                   catenae::multiband<split_t, level_t, outside::trim<2>, level_t>>::value,
                      "the maker's type is the alias's");

        const stereo_t                   in = noise();
        stereo_t                         out{};
        catenae::memory_of<decltype(mb)> memory{};
        mb.reset(memory.state);
        mb.process(memory, in, out);

        const std::array<stereo_t, 3> bands = bands_of(split, in);
        EXPECT_TRUE(same(out, sum_of(through(bass, bands[0]), through(middle, bands[1]), through(treble, bands[2]))));
        EXPECT_FALSE(same(out, in));
    }

    // Found by its name, two hops from the chain: the chain's stage<1> is the holder, and the holder's
    // band of that name is the outside stage, whose configuration a band is changed through.
    // @relation(CAT-OUTSIDE-005, CAT-EACH-BAND-009, scope=function)
    TEST(outside_multiband, ItsStageIsReachedByNameInTwoHops) {
        const split_t split = three_bands();
        const level_t level{1.0f, 0};
        auto mb = catenae::multiband_of(split, catenae::name<low>(level), catenae::name<mid>(outside::trim<2>{64}),
                                        catenae::name<high>(level));
        outside::trim<2>& middle = catenae::stage<mid>(catenae::stage<1>(mb));
        middle                   = outside::trim<2>{16};
        catenae::apply_design<high>(catenae::stage<1>(mb), level.design().with_level(0.25f));

        const stereo_t                   in = noise();
        stereo_t                         out{};
        catenae::memory_of<decltype(mb)> memory{};
        mb.reset(memory.state);
        mb.process(memory, in, out);

        const std::array<stereo_t, 3> bands = bands_of(split, in);
        EXPECT_TRUE(
            same(out, sum_of(bands[0], through(outside::trim<2>{16}, bands[1]), through(level_t{0.25f, 0}, bands[2]))));
    }

    // Its stage that keeps a line and whose latency is not exact, in the highest band: the caller aligns
    // the bands, the line is bound at the multiband's reset by the band's name, and the design is
    // changed through the two hops. Frozen, the band reads an empty line and is silent.
    // @relation(CAT-OUTSIDE-005, CAT-EACH-BAND-005, CAT-EACH-BAND-011, CAT-MULTIBAND-006, scope=function)
    TEST(outside_multiband, ItsStageKeepsItsLineInABand) {
        const split_t               split = three_bands();
        const level_t               level{0.5f, 0};
        const outside::scrub_design late{8u, 3.0f, 0.0f, false};
        auto                        mb = catenae::multiband_of<catenae::align::by_caller>(split, level, level,
                                                                                          catenae::name<high>(outside::scrub<2>{late}));
        static_assert(!catenae::stage_traits<decltype(mb)>::has_exact_latency, "the scrub's point moves");

        std::vector<float>               line(mb.backing_sizes()[0], 9.0f);
        const stereo_t                   in = noise();
        stereo_t                         out{};
        catenae::memory_of<decltype(mb)> memory{};
        mb.reset(memory.state, catenae::backing<high>(line));
        mb.process(memory, in, out);

        const std::array<stereo_t, 3> bands = bands_of(split, in);
        stereo_t                      delayed{};
        for (std::size_t i = 6; i < delayed.size(); ++i) {
            delayed[i] = bands[2][i - 6]; // 3 frames of two channels
        }
        const stereo_t bass   = through(level, bands[0]);
        const stereo_t middle = through(level, bands[1]);
        EXPECT_TRUE(same(out, sum_of(bass, middle, delayed)));

        catenae::apply_design<high>(catenae::stage<1>(mb), outside::scrub_design{8u, 3.0f, 0.0f, true});
        mb.reset(memory.state, catenae::backing<high>(line));
        mb.process(memory, in, out);
        EXPECT_TRUE(same(out, sum_of(bass, middle, stereo_t{})));
    }

    // The holder of its stage passes the generic harness as any stage does.
    // @relation(CAT-OUTSIDE-001, CAT-OUTSIDE-005, scope=function)
    TEST(outside_multiband, TheHolderOfItsStagePassesTheGenericTests) {
        const catenae::each_band bands{level_t{0.5f, 0}, outside::trim<2>{48}, level_t{0.8f, 0}};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(bands));
        EXPECT_TRUE(catenae_test::counts_are_exact(bands));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(bands, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(bands));

        const catenae::each_band_by_caller lined{outside::scrub<1>{{40u, 3.5f, 0.75f, false}}, outside::trim<1>{16}};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(lined, 200));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(lined, 300));
    }

} // namespace
