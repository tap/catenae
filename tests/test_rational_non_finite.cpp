/// @file test_rational_non_finite.cpp
/// @brief A burst of NaN and infinities through rational's stages and a chain of them: it
/// reaches only its own channel and only the outputs whose windows cover it
/// (CAT-RESAMPLE-008, CAT-RATIONAL-CHAIN-006).
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_non_finite.cpp at 4496888 (NOTICE.md): its
// three tests, in float and double. A stage is a pure FIR: every output is one sum over its
// window, cleared for each output, and nothing in a stage or a chain is computed from a
// sample's value. So a chain that took the burst and a twin fed finite samples in its place
// agree bit for bit outside the span the windows cover, stage by stage, and the other channel
// never sees it. The fixed formats have no value that is not finite, so the promise is float's
// and double's.

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "test_rational_quality.h"

namespace {

    namespace q = catenae_test::rational_quality;

    template <typename T>
    class rational_non_finite : public ::testing::Test {};

    using floating_formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(rational_non_finite, floating_formats, );

    constexpr std::size_t none = ~std::size_t{0};

    /// The burst: NaN, +infinity and -infinity in turn.
    template <typename S>
    S burst_value(std::size_t i) noexcept {
        switch (i % 3) {
        case 0:
            return std::numeric_limits<S>::quiet_NaN();
        case 1:
            return std::numeric_limits<S>::infinity();
        default:
            return -std::numeric_limits<S>::infinity();
        }
    }

    /// The outputs a stage at up/down can let a span of `in_span` spoiled input frames reach:
    /// every output whose window of `window` frames overlaps the span, rounded up, and one for
    /// the schedule's phase.
    constexpr std::size_t reach(std::size_t in_span, std::size_t window, std::size_t up, std::size_t down) noexcept {
        return ((in_span + window) * up + down - 1) / down + 1;
    }

    template <typename S>
    bool same_bits(S a, S b) noexcept {
        return std::memcmp(&a, &b, sizeof(S)) == 0;
    }

    /// What the comparison saw, block by block as the outputs arrived: channel 0 carries the
    /// burst, and channel 1 must be its twin's throughout.
    struct tally {
        std::size_t outputs        = 0;    ///< the output frames seen
        std::size_t hits           = 0;    ///< channel 0's outputs that differ from the twin's
        std::size_t first          = none; ///< the first of them
        std::size_t last           = 0;    ///< the last of them
        std::size_t other_moved    = none; ///< the first output where channel 1 differs
        std::size_t finite_moved   = none; ///< the first differing output that is finite
        std::size_t nonfinite_kept = none; ///< the first matching output that is not finite
    };

    template <typename S>
    void observe(tally& t, const std::vector<S>& hit, const std::vector<S>& twin, std::size_t frames) {
        for (std::size_t n = 0; n < frames; ++n, ++t.outputs) {
            if (!same_bits(hit[2 * n + 1], twin[2 * n + 1]) && t.other_moved == none) {
                t.other_moved = t.outputs;
            }
            const S y = hit[2 * n];
            if (!same_bits(y, twin[2 * n])) {
                if (std::isfinite(y) && t.finite_moved == none) {
                    t.finite_moved = t.outputs;
                }
                t.first = t.first == none ? t.outputs : t.first;
                t.last  = t.outputs;
                ++t.hits;
            }
            else if (!std::isfinite(y) && t.nonfinite_kept == none) {
                t.nonfinite_kept = t.outputs;
            }
        }
    }

    /// Two of `Chain` side by side in two channels, the first with a burst of `burst` frames
    /// that are not finite on channel 0. The promise: the burst reaches channel 0 alone, as
    /// outputs that are not finite, all within `bound` frames, and the stream goes on, the
    /// twin's bits, for more than four times `bound` after them.
    template <typename Chain>
    void burst_clears(const Chain& c, std::size_t burst, std::size_t bound, const char* what) {
        using v                        = typename Chain::input_port::value_type;
        constexpr std::size_t block    = 32;
        constexpr std::size_t blocks   = q::emulated ? 150 : 300; // 9,600 input frames; half emulated
        constexpr std::size_t burst_at = q::emulated ? 1500 : 3000;

        const auto hit  = std::make_unique<catenae::memory_of<Chain>>();
        const auto twin = std::make_unique<catenae::memory_of<Chain>>();
        c.reset(hit->state);
        c.reset(twin->state);
        std::vector<v> in_hit(block * 2);
        std::vector<v> in_twin(block * 2);
        std::vector<v> out_hit(Chain::max_outputs_for(block) * 2);
        std::vector<v> out_twin(out_hit.size());
        tally          t;

        for (std::size_t b = 0; b < blocks; ++b) {
            for (std::size_t f = 0; f < block; ++f) {
                const std::size_t i     = b * block + f;
                const auto        at    = static_cast<double>(i);
                const auto        left  = static_cast<v>(0.5 * std::sin(2.0 * q::pi * 0.0207 * at));
                const auto        right = static_cast<v>(0.5 * std::sin(2.0 * q::pi * 0.0091 * at));
                const bool        spoil = i >= burst_at && i < burst_at + burst;
                in_hit[2 * f]           = spoil ? burst_value<v>(i) : left;
                in_twin[2 * f]          = left;
                in_hit[2 * f + 1]       = right;
                in_twin[2 * f + 1]      = right;
            }
            const std::size_t made = c.process(*hit, catenae::span<const v>(in_hit.data(), in_hit.size()),
                                               catenae::span<v>(out_hit.data(), out_hit.size()));
            ASSERT_EQ(c.process(*twin, catenae::span<const v>(in_twin.data(), in_twin.size()),
                                catenae::span<v>(out_twin.data(), out_twin.size())),
                      made);
            observe(t, out_hit, out_twin, made);
        }

        EXPECT_EQ(t.other_moved, none) << what << ": the burst reached the other channel";
        EXPECT_EQ(t.finite_moved, none) << what << ": a finite output moved";
        EXPECT_EQ(t.nonfinite_kept, none) << what << ": an output that is not finite outside the burst's reach";
        ASSERT_GT(t.hits, 0u) << what << ": the burst never reached the output";
        EXPECT_LE(t.last - t.first + 1, bound) << what;
        EXPECT_GT(t.outputs - t.last, 4 * bound) << what << ": the stream goes on, clean, long after the burst";
        std::printf("[ measured ] %s, %u-bit: a burst of %u frames spoils %u outputs over a span of %u, bound %u\n",
                    what, q::printable(8 * sizeof(v)), q::printable(burst), q::printable(t.hits),
                    q::printable(t.last - t.first + 1), q::printable(bound));
    }

    constexpr std::size_t burst_frames = 24;

    // SampleRateTap measured (GCC 13, x86-64, Release, economy, float and double alike): up 3,
    // 110 outputs over a span of 128 against a bound of 133 (inside the span the copy phase's
    // outputs of finite inputs stay clean); down 2, 31 over 31 against 32; the chain up by 8
    // (up 2, up 4), 343 over 367 against 389.

    // @relation(CAT-RESAMPLE-008, scope=function)
    TYPED_TEST(rational_non_finite, BurstClearsAfterOneWindowInterpolator) {
        using chain = catenae::rational_chain<TypeParam, 2, catenae::economy, catenae::ratio_t<3, 1>>;
        const chain c{};
        burst_clears(c, burst_frames, reach(burst_frames, c.template stage<0>().tail_frames(), 3, 1), "up 3");
    }

    // @relation(CAT-RESAMPLE-008, scope=function)
    TYPED_TEST(rational_non_finite, BurstClearsAfterOneWindowDecimator) {
        using chain = catenae::rational_chain<TypeParam, 2, catenae::economy, catenae::ratio_t<1, 2>>;
        const chain c{};
        burst_clears(c, burst_frames, reach(burst_frames, c.template stage<0>().tail_frames(), 1, 2), "down 2");
    }

    // The span widens stage by stage, each stage's reach applied to the last one's.
    //
    // @relation(CAT-RATIONAL-CHAIN-006, scope=function)
    TYPED_TEST(rational_non_finite, BurstClearsAfterOneWindowPerStageThroughAChain) {
        using chain = catenae::up2_up4<TypeParam, 2>; // 8/1: up 2, up 4
        const chain c{};
        std::size_t span = burst_frames;
        span             = reach(span, c.template stage<0>().tail_frames(), 2, 1);
        span             = reach(span, c.template stage<1>().tail_frames(), 4, 1);
        burst_clears(c, burst_frames, span, "up 2 then up 4");
    }

} // namespace
