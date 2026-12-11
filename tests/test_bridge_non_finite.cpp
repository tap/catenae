/// @file test_bridge_non_finite.cpp
/// @brief bridge fed NaNs and infinities: a burst reaches the outputs whose window holds it, on
/// its own channel, and nothing after.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's bridge/tests/test_non_finite.cpp at 4496888 (NOTICE.md), as a test
// of catenae's stage in float and in double. bridge is an FIR: each output is one dot product over
// the newest T frames, its sum begun again at each output, and nothing in the stage is computed
// from a frame's value. So the stage that took the burst and a twin fed finite frames in its place
// agree bit for bit outside the burst's reach: the history flushes it, with no reset (PLAN.md 3.4:
// it is a recursive state a non-finite value poisons). The fixed formats have no such value.

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/bridge.h"
#include "catenae/profile.h"
#include "catenae_test/analysis.h"
#include "test_bridge_drive.h"

namespace {

    namespace an = catenae_test::analysis;
    namespace bd = catenae_test::bridge_drive;

    constexpr std::size_t channels  = 2;
    constexpr std::size_t block     = 32; ///< frames a call
    constexpr std::size_t burst_len = 24; ///< frames of the burst
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t blocks   = 100; // under an emulator a quarter of the stream: 3,200 frames
    constexpr std::size_t burst_at = 1000;
#else
    constexpr std::size_t blocks   = 400; // SampleRateTap's: 12,800 frames
    constexpr std::size_t burst_at = 4000;
#endif

    template <typename T>
    class bridge_non_finite_formats : public ::testing::Test {};

    using floating_formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(bridge_non_finite_formats, floating_formats, );

    /// The burst: a NaN, an infinity and a negative infinity in turn.
    template <typename S>
    S burst_value(std::size_t i) {
        if (i % 3 == 0) {
            return std::numeric_limits<S>::quiet_NaN();
        }
        return i % 3 == 1 ? std::numeric_limits<S>::infinity() : -std::numeric_limits<S>::infinity();
    }

    template <typename S>
    bool same_bits(S a, S b) {
        return std::memcmp(&a, &b, sizeof(S)) == 0;
    }

    /// The comparison, made buffer by buffer as the outputs arrive: channel 0 carries the burst,
    /// and the other channel is its twin's throughout.
    template <typename S>
    struct burst_tally {
        static constexpr std::size_t none = ~std::size_t{0};

        std::size_t outputs      = 0;
        std::size_t hits         = 0;    ///< channel 0's outputs that differ from the twin's
        std::size_t first        = none; ///< the first of them
        std::size_t last         = 0;    ///< the last of them
        std::size_t other_moved  = none; ///< the first output where the other channel differs
        std::size_t finite_moved = none; ///< the first differing output that is finite
        std::size_t nonfinite_ok = none; ///< the first output equal to the twin's that is not finite

        void observe_frame(const S* hit, const S* twin) {
            if (!same_bits(hit[1], twin[1]) && other_moved == none) {
                other_moved = outputs;
            }
            const S y = hit[0];
            if (!same_bits(y, twin[0])) {
                if (std::isfinite(y) && finite_moved == none) {
                    finite_moved = outputs;
                }
                first = first == none ? outputs : first;
                last  = outputs;
                ++hits;
            }
            else if (!std::isfinite(y) && nonfinite_ok == none) {
                nonfinite_ok = outputs;
            }
            ++outputs;
        }

        /// The contract: the burst reached channel 0 alone, as outputs that are not finite, all
        /// within `bound` of each other, and the stream went on, the twin's, for more than
        /// `clean_after` outputs after them.
        void expect(std::size_t bound, std::size_t clean_after) const {
            EXPECT_EQ(other_moved, none) << "the burst reached the other channel";
            EXPECT_EQ(finite_moved, none) << "a finite output moved";
            EXPECT_EQ(nonfinite_ok, none) << "an output outside the burst's reach is not finite";
            ASSERT_GT(hits, 0u) << "the burst never reached the output";
            EXPECT_LE(last - first + 1, bound);
            EXPECT_GT(outputs - last, clean_after) << "the stream goes on, clean, long after the burst";
        }
    };

    /// Frame `i` of the stream: 997 Hz in channel 0 and 441 Hz in channel 1 at half scale, at
    /// 44.1 kHz, the burst in channel 0 where `burst` asks for it.
    template <typename S>
    void frame_at(std::size_t i, bool burst, S* frame) {
        const double t = static_cast<double>(i);
        frame[0]       = burst && i >= burst_at && i < burst_at + burst_len
                             ? burst_value<S>(i)
                             : static_cast<S>(0.5 * std::sin(2.0 * an::pi * 997.0 * t / 44100.0));
        frame[1]       = static_cast<S>(0.5 * std::sin(2.0 * an::pi * 441.0 * t / 44100.0));
    }

    template <typename S, typename Ratio>
    void a_burst_clears_after_one_window() {
        using stage                = catenae::bridge<S, channels, Ratio>; // economy
        constexpr std::size_t l    = Ratio::up;
        constexpr std::size_t m    = Ratio::down;
        constexpr std::size_t taps = stage::row_length();
        const stage           s{};
        const auto            hit  = std::make_unique<typename stage::state>();
        const auto            twin = std::make_unique<typename stage::state>();
        catenae::no_workspace ws{};
        s.reset(*hit);
        s.reset(*twin);
        std::vector<S> in_hit(block * channels);
        std::vector<S> in_twin(block * channels);
        std::vector<S> out_hit(stage::max_outputs_for(block) * channels);
        std::vector<S> out_twin(stage::max_outputs_for(block) * channels);
        burst_tally<S> tally;
        for (std::size_t b = 0; b < blocks; ++b) {
            for (std::size_t f = 0; f < block; ++f) {
                frame_at(b * block + f, true, &in_hit[f * channels]);
                frame_at(b * block + f, false, &in_twin[f * channels]);
            }
            const std::size_t made = s.run(*hit, ws, catenae::span<const S>(in_hit.data(), in_hit.size()),
                                           catenae::span<S>(out_hit.data(), out_hit.size()));
            ASSERT_EQ(s.run(*twin, ws, catenae::span<const S>(in_twin.data(), in_twin.size()),
                            catenae::span<S>(out_twin.data(), out_twin.size())),
                      made);
            for (std::size_t n = 0; n < made; ++n) {
                tally.observe_frame(&out_hit[n * channels], &out_twin[n * channels]);
            }
        }
        // Every output that differs from the twin's is not finite (it multiplied a frame of the
        // burst), and they all lie within one window of the burst, carried through the ratio.
        const std::size_t bound = ((burst_len + taps) * l + m - 1) / m + 1;
        tally.expect(bound, 8 * taps);
        EXPECT_GE(tally.hits, burst_len * l / m);
        const std::size_t span  = tally.last - tally.first + 1;
        const std::size_t clean = tally.outputs - tally.last - 1;
        std::printf("[ measured ] bridge %3u/%3u economy %-6s burst of %u frames: %u outputs not finite over a span "
                    "of %u (bound %u, T = %u), then %u the twin's\n",
                    static_cast<unsigned>(l), static_cast<unsigned>(m),
                    std::is_same<S, float>::value ? "float" : "double", static_cast<unsigned>(burst_len),
                    static_cast<unsigned>(tally.hits), static_cast<unsigned>(span), static_cast<unsigned>(bound),
                    static_cast<unsigned>(taps), static_cast<unsigned>(clean));
    }

    // A burst of 24 frames of NaN and of either infinity in one channel of a stereo stream, a call
    // of 32 frames at a time: at most ceil((24 + T) L / M) + 1 outputs of that channel are not
    // finite, at least 24 L / M of them, every other output of the stream is the twin's bit for bit,
    // the other channel's among them, and more than 8 T clean outputs follow. Going up at economy
    // (T = 38), 67 outputs over a span of 67 against a bound of 69, in float as SampleRateTap
    // measured and in double (66 where the emulated legs put the burst, at frame 1,000).
    // SampleRateTap's BurstClearsAfterOneWindowUp. It follows from the card's formula, each output a
    // sum over its own window and nothing else, which is the requirement cited.
    // @relation(CAT-BRIDGE-011, scope=function)
    TYPED_TEST(bridge_non_finite_formats, ABurstGoingUpClearsAfterOneWindow) {
        a_burst_clears_after_one_window<TypeParam, bd::up>();
    }

    // Going down at economy (T = 58), 75 outputs over a span of 75 against a bound of 77.
    // SampleRateTap's BurstClearsAfterOneWindowDown.
    // @relation(CAT-BRIDGE-011, scope=function)
    TYPED_TEST(bridge_non_finite_formats, ABurstGoingDownClearsAfterOneWindow) {
        a_burst_clears_after_one_window<TypeParam, bd::down>();
    }

} // namespace
