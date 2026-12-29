// Copyright 2026 Timothy Place

/// @file test_large.cpp
/// @brief Holders past 512 bytes: five bands of light stages, in a chain and a multiband; and, over a
/// library with patch/d54.patch, a large multiband in one arm of a `parallel` beside a dry arm.
///
/// Throwaway (docs/sketches/multiband). The first runs over the library as it is, because `each_band` says
/// it is a chain there. CMakeLists.txt defines SKETCH_HAS_IS_SIZE_EXEMPT where the library has the patch.

#include <cstdio>

#include <gtest/gtest.h>

#include "catenae/named.h"
#include "catenae/svf.h"
#include "catenae_test/harness.h"
#include "dry_path.h"
#include "multiband_support.h"

namespace {

    using catenae::operator|;
    using holder_test::count;
    using holder_test::crossed;
    using holder_test::level;
    using holder_test::noise;
    using holder_test::run;
    using holder_test::same_bits;
    using sketch::crossover;
    using sketch::redesign;

    /// A light band: two filters and a gain, 152 bytes.
    auto shaped() {
        const auto f = catenae::svf<float, 2>::from_spec(catenae::svf_spec<float>{}).value();
        return f | f | level<float, 2>(0.5);
    }

    /// The one stage in every band, no band held back: a filter's latency is not exact.
    template <typename Crossover, typename Stage, std::size_t... I>
    auto filtered(const Crossover& x, const Stage& stage, std::index_sequence<I...>) {
        return sketch::multiband_of<catenae::align::by_caller>(x, (static_cast<void>(I), stage)...);
    }

    TEST(large, FiveLightBandsPass512Bytes) {
        const auto x  = crossed<crossover<float, 2, 5, 4, redesign::steps>>();
        const auto mb = filtered(x, shaped(), std::make_index_sequence<5>{});
        using bands_t = std::remove_const_t<std::remove_reference_t<decltype(catenae::stage<1>(mb))>>;
        std::printf("[ holder ] five bands of svf | svf | gain: each_band %lu bytes, one band %lu, the multiband %lu\n",
                    count(sizeof(bands_t)), count(sizeof(shaped())), count(sizeof(mb)));
        static_assert(sizeof(bands_t) > catenae::max_configuration_bytes, "past a stage's size");
        EXPECT_TRUE(catenae_test::reset_ignores_storage(mb));
        EXPECT_TRUE(catenae_test::counts_are_exact(mb));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(mb, false));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(mb));
    }

#if defined(SKETCH_HAS_IS_SIZE_EXEMPT)
    // The multiband of 848 bytes in one arm, a dry gain in the other: a chain in an arm compiles today, and
    // its parallel, being larger than a stage may be, only with the patch.
    TEST(large, AMultibandInOneArmBesideADryArm) {
        const auto x  = crossed<crossover<float, 2, 5, 4, redesign::steps>>();
        const auto mb = filtered(x, shaped(), std::make_index_sequence<5>{});
        using mb_t    = std::remove_const_t<decltype(mb)>;
        const auto arms =
            catenae::parallel<catenae::gain<float, 2>, mb_t, catenae::align::by_caller>(level<float, 2>(1.0), mb);
        using arms_t     = std::remove_const_t<decltype(arms)>;
        const auto named = catenae::name<struct wide>(arms);
        static_assert(sizeof(arms_t) > catenae::max_configuration_bytes && catenae::is_size_exempt<arms_t>::value,
                      "past it, and exempt");
        static_assert(catenae::is_size_exempt<decltype(named)>::value, "named, the same");
        const auto in  = noise<float>(700, 4);
        const auto out = run(catenae::chain(named), in, 53);
        EXPECT_TRUE(same_bits(holder_test::channels(out, 4, 0, 2), holder_test::channels(in, 4, 0, 2)));
        EXPECT_TRUE(same_bits(holder_test::channels(out, 4, 2, 2), run(mb, holder_test::channels(in, 4, 2, 2), 700)));
        std::printf("[ holder ] a multiband of %lu bytes beside a dry gain: a parallel of %lu\n", count(sizeof(mb_t)),
                    count(sizeof(arms_t)));
    }
#endif

} // namespace
