/// @file test_rational_latency_and_gain.cpp
/// @brief rational's stages and chains on an impulse, on DC and on a tone: the one rounding's
/// ties round half up, the impulse's peak lands on the exact latency, DC comes out at unity, and
/// a passband tone is the analytic sine delayed by the latency.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests at 4496888 (NOTICE.md): test_stage.cpp's
// stage_test.ImpulseTiesRoundHalfUp, Stage.LatencyIsTheExactRationalAndMatchesTheImpulse,
// stage_test.DcGainIsExactlyOne and the half of Stage.AgreesWithDspTapDecimatorsWithinThe-
// DesignDifference that is this engine's (DspTap's decimator is not in catenae), and
// test_chain.cpp's Chain.LatencyIsTheExactRationalSumAndMatchesTheImpulse and
// chain_test.DcGainIsExactlyOne.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/profile.h"
#include "catenae/rational_chain.h"
#include "catenae/resample.h"
#include "catenae/sample_traits.h"
#include "test_rational_quality.h"

namespace {

    namespace q = catenae_test::rational_quality;

    template <std::size_t L, std::size_t M>
    using r = catenae::ratio_t<L, M>;

    template <typename T>
    class rational_fixed_rounding : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(rational_fixed_rounding, fixed_formats, );

    template <typename T>
    class rational_gain : public ::testing::Test {};

    using every_format = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(rational_gain, every_format, );

    // ---- The one rounding's ties -------------------------------------------------------------

    /// floor(p / 2^bits), without shifting a signed value.
    constexpr std::int64_t floor_shift(std::int64_t p, unsigned bits) noexcept {
        const std::int64_t den = std::int64_t{1} << bits;
        return p >= 0 ? p / den : -((-p + den - 1) / den);
    }

    /// The test's own oracle for one product a c through a stage's one rounding point, written
    /// from the traits' card (catenae/sample_traits.h) and not borrowed from the stage: Q15's
    /// product is exact in Q29, Q31's pre-shifted 16 bits to Q45; either rounds 14 bits, and k
    /// more for a table at the gain 2^k, half up, and saturates. `ties` counts the products
    /// whose discarded bits were exactly one half. The one path whose oracle is the library's
    /// own code is Q15 divided by a gain that is not a power of two (down by 3 and by 6):
    /// finalize_divided's multiply-back, whose departure from the exact quotient near a rounding
    /// boundary its card states (CAT-TRAITS-004); no tie is counted there.
    template <typename S, std::size_t Gain>
    catenae::storage_t<S> one_product(catenae::storage_t<S> a, std::int64_t c,
                                      [[maybe_unused]] std::size_t& ties) noexcept {
        using v                  = catenae::storage_t<S>;
        constexpr bool     is_15 = std::is_same<S, catenae::q15>::value;
        const std::int64_t p     = is_15 ? std::int64_t{a} * c : floor_shift(std::int64_t{a} * c, 16);
        if constexpr (is_15 && (Gain & (Gain - 1)) != 0) {
            return catenae::finalize_divided<v, static_cast<std::uint32_t>(Gain)>(p);
        }
        else {
            unsigned k = 0;
            while ((std::size_t{1} << k) < Gain) {
                ++k;
            }
            const unsigned     shift = 14 + k;
            const std::int64_t den   = std::int64_t{1} << shift;
            const std::int64_t half  = den / 2;
            ties += ((p % den) + den) % den == half ? 1u : 0u;
            const std::int64_t rounded = floor_shift(p + half, shift);
            const std::int64_t low     = std::numeric_limits<v>::min();
            const std::int64_t high    = std::numeric_limits<v>::max();
            return static_cast<v>(std::min(std::max(rounded, low), high));
        }
    }

    /// What an impulse `impulse` at input offset d makes of output n: one stored coefficient through
    /// the one rounding, or zero. The L-phase machine: output n reads row (n M) mod L at the tap
    /// that x[d] meets, T - 1 - (floor(n M / L) - d). The commutator: x[d] sits in line d, read by
    /// branch (M - d) mod M one output later unless d is 0.
    template <typename S, typename Ratio, typename Profile>
    catenae::storage_t<S> impulse_output(catenae::storage_t<S> impulse, std::size_t d, std::size_t n,
                                         std::size_t& ties) {
        using stage                 = catenae::rational<S, 1, Ratio, Profile>;
        constexpr std::size_t l     = Ratio::up;
        constexpr std::size_t m     = Ratio::down;
        constexpr std::size_t gain  = stage::table_gain();
        const std::size_t     t_len = stage::row_length();
        if constexpr (l == 1) {
            if (d > 0 && n == 0) {
                return catenae::storage_t<S>{0};
            }
            const std::size_t s = d == 0 ? n : n - 1;
            if (s >= t_len) {
                return catenae::storage_t<S>{0};
            }
            return one_product<S, gain>(impulse, stage::coefficient((m - d) % m, t_len - 1 - s), ties);
        }
        else {
            const std::size_t newest = n * m / l;
            if (newest < d || newest - d >= t_len) {
                return catenae::storage_t<S>{0};
            }
            return one_product<S, gain>(impulse, stage::coefficient((n * m) % l, t_len - 1 - (newest - d)), ties);
        }
    }

    /// An impulse of `amplitude` at each input offset d below M reproduces one stored
    /// coefficient an output (impulse_output); the count of ties it met.
    template <typename S, typename Ratio, typename Profile>
    std::size_t impulse_reproduces_the_table(catenae::storage_t<S> amplitude) {
        using stage                 = catenae::rational<S, 1, Ratio, Profile>;
        using v                     = catenae::storage_t<S>;
        constexpr std::size_t l     = Ratio::up;
        constexpr std::size_t m     = Ratio::down;
        const std::size_t     t_len = stage::row_length();
        std::size_t           ties  = 0;
        for (std::size_t d = 0; d < m; ++d) {
            std::vector<v> x((t_len * (l == 1 ? m : l) + 2) * m + d, v{0});
            x[d]                   = amplitude;
            const std::vector<v> y = q::run_words<stage>(x);
            for (std::size_t n = 0; n < y.size(); ++n) {
                const v expected = impulse_output<S, Ratio, Profile>(x[d], d, n, ties);
                if (y[n] != expected) {
                    ADD_FAILURE() << l << "/" << m << ", impulse at " << d << ", output " << n << ": got " << +y[n]
                                  << ", expected " << +expected;
                    return ties;
                }
            }
        }
        return ties;
    }

    /// The impulse whose one product's discarded bits are exactly one half for every odd stored
    /// coefficient. Q15 at unity gain: 8192, a quarter of full scale; divided by 2: 16384; by 4
    /// and 8: -32768, where the ties fall on the coefficients congruent to 2 mod 4 at the gain 8.
    /// Q31 and Q4.27: 2^29.
    template <typename S, std::size_t Gain>
    constexpr catenae::storage_t<S> tie_amplitude() noexcept {
        if constexpr (std::is_same<S, catenae::q15>::value) {
            return Gain == 1 ? std::int16_t{8192}
                             : (Gain == 2 ? std::int16_t{16384} : std::numeric_limits<std::int16_t>::min());
        }
        else {
            return std::int32_t{1} << 29;
        }
    }

    /// The tie direction of the one rounding, a path at a time: every output of tie_amplitude's
    /// impulse over an odd stored coefficient is a tie and must round up. Noise and DC never
    /// land on a tie; this does, and asserts that it did.
    template <typename S, typename Ratio, typename Profile>
    void ties_round_half_up() {
        constexpr std::size_t gain  = catenae::rational<S, 1, Ratio, Profile>::table_gain();
        constexpr bool        is_15 = std::is_same<S, catenae::q15>::value;
        const std::size_t     ties  = impulse_reproduces_the_table<S, Ratio, Profile>(tie_amplitude<S, gain>());
        if constexpr (is_15 && (gain & (gain - 1)) != 0) {
            EXPECT_EQ(ties, 0u) << "the multiply-back path counts none";
        }
        else {
            EXPECT_GE(ties, 1u) << Ratio::up << "/" << Ratio::down
                                << ": no tie was met: the amplitude does not probe the rounding point";
        }
    }

    // @relation(CAT-RESAMPLE-002, CAT-TRAITS-002, scope=function)
    TYPED_TEST(rational_fixed_rounding, AnImpulsesTiesRoundHalfUp) {
        using eco = catenae::economy;
        ties_round_half_up<TypeParam, r<2, 1>, eco>();
        ties_round_half_up<TypeParam, r<3, 1>, eco>();
        ties_round_half_up<TypeParam, r<3, 2>, eco>();
        ties_round_half_up<TypeParam, r<1, 2>, eco>();                  // Q15: divided by 2
        ties_round_half_up<TypeParam, r<1, 4>, eco>();                  // Q15: divided by 4
        ties_round_half_up<TypeParam, r<1, 8>, eco>();                  // Q15: divided by 8
        ties_round_half_up<TypeParam, r<2, 3>, eco>();                  // Q15: rows at the gain 2
        ties_round_half_up<TypeParam, r<3, 8>, eco>();                  // Q15: rows at the gain 4
        ties_round_half_up<TypeParam, r<1, 3>, catenae::transparent>(); // Q15: the multiply-back
    }

    // ---- Latency -----------------------------------------------------------------------------

    /// (N - 1) / (2 M) output frames, exactly, and by an impulse: one at input d, chosen so
    /// that the centre tap lands on an output (c + d L = 0 mod M), peaks at output
    /// (c + d L) / M, the latency after d L / M. Going up by an integer the centre tap is 1
    /// exactly, so the peak is the impulse.
    template <typename Ratio, typename Profile>
    void stage_latency_is_the_impulses() {
        using stage             = catenae::rational<float, 1, Ratio, Profile>;
        using design            = catenae::nyquist_at<Profile, (Ratio::up > Ratio::down ? Ratio::up : Ratio::down), 1>;
        constexpr std::size_t l = Ratio::up;
        constexpr std::size_t m = Ratio::down;
        constexpr std::size_t centre = (design::taps - 1) / 2;
        static_assert(std::uint64_t{stage::exact_latency.up} * m == std::uint64_t{centre} * stage::exact_latency.down,
                      "the latency is (N - 1) / (2 M)");
        std::size_t d = 0;
        while ((centre + d * l) % m != 0) {
            ++d;
        }
        std::vector<float> x(design::taps * m + 16, 0.0f);
        x[d]                        = 1.0f;
        const std::vector<float> y  = q::run_words<stage>(x);
        const auto               at = static_cast<std::size_t>(std::max_element(y.begin(), y.end()) - y.begin());
        EXPECT_EQ(at, (centre + d * l) / m) << l << "/" << m << " at " << q::profile_names[q::profile_index<Profile>()];
        if constexpr (m == 1) {
            EXPECT_EQ(y[at], 1.0f) << l << "/" << m << ": the centre tap is 1";
        }
    }

    // @relation(CAT-RESAMPLE-003, scope=function)
    TEST(rational_latency, AStagesImpulsePeaksOnItsExactLatency) {
        q::for_each_profile([]([[maybe_unused]] auto p) {
            using profile = typename decltype(p)::type;
            q::for_each_ratio([]([[maybe_unused]] auto ratio) {
                stage_latency_is_the_impulses<typename decltype(ratio)::type, profile>();
            });
        });
    }

    /// A chain's exact latency is `up` / `down` output frames, and its impulse response's
    /// largest magnitude is within half a frame of it.
    template <typename Chain>
    void chain_latency_is_the_impulses(std::uint32_t up, std::uint32_t down, const char* what) {
        static_assert(Chain::has_exact_latency, "a chain of Nyquist stages has an exact latency");
        EXPECT_EQ(std::uint64_t{Chain::exact_latency.up} * down, std::uint64_t{up} * Chain::exact_latency.down) << what;
        const double expect = static_cast<double>(up) / static_cast<double>(down);
        const Chain  c{};
        const auto   m = std::make_unique<catenae::memory_of<Chain>>();
        c.reset(m->state);
        const std::size_t  n_in = c.frames_needed(m->state, static_cast<std::size_t>(2.0 * expect) + 16);
        std::vector<float> x(n_in, 0.0f);
        x[0]                        = 1.0f;
        const std::vector<float> y  = q::run_chain_words<Chain>(x);
        std::size_t              at = 0;
        for (std::size_t n = 1; n < y.size(); ++n) {
            at = std::fabs(y[n]) > std::fabs(y[at]) ? n : at;
        }
        EXPECT_LE(std::fabs(static_cast<double>(at) - expect), 0.5 + 1e-9) << what << ": the peak is at " << at;
    }

    // SampleRateTap's numbers at economy: up 3 (N = 59: 29 frames at 3 r) then up 4 at divisor 3
    // (N = 31: 15 at 12 r) then up 4 at divisor 12 (N = 23: 11 at 48 r) is 29 16 + 15 4 + 11 =
    // 535 frames; the mixed ratios' chains are ones no row of the coverage matrix runs.
    // SampleRateTap's case of up 2, up 8, up 3 is not carried: its last stage is designed at
    // divisor 16, which catenae pins no design for (compile_fail/rational_chain_unpinned_divisor).
    //
    // @relation(CAT-RATIONAL-CHAIN-002, CAT-RESAMPLE-003, scope=function)
    TEST(rational_latency, AChainsImpulsePeaksOnTheExactSumOfItsStages) {
        using eco = catenae::economy;
        chain_latency_is_the_impulses<catenae::up3_up4_up4<float, 1>>(535, 1, "up 3, up 4, up 4");
        chain_latency_is_the_impulses<catenae::down4_down4_down3<float, 1>>(535, 48, "down 4, down 4, down 3");
        chain_latency_is_the_impulses<catenae::up2_up4<float, 1>>(91, 1, "up 2, up 4");
        chain_latency_is_the_impulses<catenae::down4_down2<float, 1>>(91, 8, "down 4, down 2");
        chain_latency_is_the_impulses<catenae::rational_chain<float, 1, eco, r<3, 8>, r<1, 3>>>(271, 24, "3/8, down 3");
        chain_latency_is_the_impulses<catenae::rational_chain<float, 1, eco, r<3, 1>, r<8, 3>>>(271, 3, "up 3, 8/3");
        chain_latency_is_the_impulses<catenae::up2_up2<float, 1>>(47, 1, "up 2, up 2");
        chain_latency_is_the_impulses<catenae::down2_down2<float, 1>>(47, 4, "down 2, down 2");
    }

    // ---- DC ----------------------------------------------------------------------------------

    /// A constant at half of full scale comes out the constant once the window is full: exactly
    /// in fixed point, where every row sums to its gain exactly; within `tolerance` in double
    /// and float.
    template <typename V>
    void is_the_level(const std::vector<V>& y, std::size_t from, V level, [[maybe_unused]] double double_bound,
                      [[maybe_unused]] double float_bound, const char* what) {
        ASSERT_GT(y.size(), from) << what;
        for (std::size_t n = from; n < y.size(); ++n) {
            if constexpr (std::is_same<V, double>::value) {
                ASSERT_NEAR(y[n], level, double_bound) << what << ", output " << n;
            }
            else if constexpr (std::is_same<V, float>::value) {
                ASSERT_NEAR(static_cast<double>(y[n]), static_cast<double>(level), float_bound)
                    << what << ", output " << n;
            }
            else {
                ASSERT_EQ(y[n], level) << what << ", output " << n;
            }
        }
    }

    template <typename S, typename Ratio>
    void stage_dc_gain_is_one(const char* what) {
        using stage                = catenae::rational<S, 1, Ratio>;
        using v                    = catenae::storage_t<S>;
        const v              level = q::to_sample<v>(0.5);
        const std::vector<v> x(4 * stage{}.tail_frames() + 64, level);
        const std::vector<v> y = q::run_words<stage>(x);
        is_the_level<v>(y, y.size() / 2, level, 1e-14, 2e-7, what);
    }

    // SampleRateTap's bounds: 1e-14 in double and 2e-7 in float for one stage, exact in fixed
    // point.
    //
    // @relation(CAT-RESAMPLE-002, scope=function)
    TYPED_TEST(rational_gain, AStagesDcGainIsExactlyOne) {
        stage_dc_gain_is_one<TypeParam, r<2, 1>>("up 2");
        stage_dc_gain_is_one<TypeParam, r<1, 3>>("down 3");
        stage_dc_gain_is_one<TypeParam, r<2, 3>>("2/3");
        stage_dc_gain_is_one<TypeParam, r<3, 2>>("3/2");
        stage_dc_gain_is_one<TypeParam, r<1, 8>>("down 8");
    }

    template <typename Chain>
    void chain_dc_gain_is_one(const char* what) {
        using v = typename Chain::input_port::value_type;
        const Chain c{};
        const auto  m = std::make_unique<catenae::memory_of<Chain>>();
        c.reset(m->state);
        const v              level = q::to_sample<v>(0.5);
        const std::vector<v> x(c.frames_needed(m->state, 400), level);
        const std::vector<v> y = q::run_chain_words<Chain>(x);
        ASSERT_GE(y.size(), 400u) << what;
        is_the_level<v>(y, y.size() - 100, level, 3e-14, 6e-7, what);
    }

    // A constant goes through every stage exactly in fixed point; in float and double within the
    // single stage's bound times the three stages (SampleRateTap's 3e-14 and 6e-7).
    //
    // @relation(CAT-RATIONAL-CHAIN-007, scope=function)
    TYPED_TEST(rational_gain, AChainsDcGainIsExactlyOne) {
        // A mixed ratio's rows at the gain 2 in Q15, between two decimators.
        chain_dc_gain_is_one<catenae::rational_chain<TypeParam, 1, catenae::economy, r<1, 3>, r<3, 4>, r<1, 2>>>(
            "down 3, 3/4, down 2");
        chain_dc_gain_is_one<catenae::down4_down4_down3<TypeParam, 1>>("down 4, down 4, down 3");
    }

    // ---- A tone in the passband --------------------------------------------------------------

    /// A 997 Hz tone at half of full scale through down by M to 16 kHz, in float: once settled,
    /// the output is the analytic sine delayed by the stage's exact latency, within the design's
    /// ripple at economy. Returns the worst departure.
    template <std::size_t M>
    double tone_follows_the_sine() {
        using stage                = catenae::rational<float, 1, r<1, M>>;
        constexpr double      rate = 16000.0 * static_cast<double>(M);
        constexpr double      tone = 997.0;
        constexpr std::size_t n_in = (q::emulated ? 1024 : 4096) * M;
        std::vector<float>    x(n_in);
        for (std::size_t i = 0; i < n_in; ++i) {
            x[i] = static_cast<float>(0.5 * std::sin(2.0 * q::pi * tone * static_cast<double>(i) / rate));
        }
        const std::vector<float> y = q::run_words<stage>(x);
        // The latency in input frames: (N - 1) / 2.
        const double delay = static_cast<double>(stage::exact_latency.up) * static_cast<double>(M)
                             / static_cast<double>(stage::exact_latency.down);
        double worst = 0.0;
        for (std::size_t k = y.size() / 4; k < y.size() - y.size() / 8; ++k) {
            const double at    = static_cast<double>(k) * static_cast<double>(M) - delay;
            const double ideal = 0.5 * std::sin(2.0 * q::pi * tone * at / rate);
            worst              = std::max(worst, std::fabs(static_cast<double>(y[k]) - ideal));
        }
        return worst;
    }

    // SampleRateTap's bound for this engine's stages: 3e-4 of the tone (0.0025 dB), the
    // half-, third- and sixth-band designs' ripple, with the latency exact to the frame.
    //
    // @relation(CAT-RESAMPLE-003, scope=function)
    TEST(rational_latency, APassbandToneIsTheSineDelayedByTheLatency) {
        const std::array<double, 3> worst = {tone_follows_the_sine<2>(), tone_follows_the_sine<3>(),
                                             tone_follows_the_sine<6>()};
        EXPECT_LT(worst[0], 0.5 * 3e-4) << "down by 2";
        EXPECT_LT(worst[1], 0.5 * 3e-4) << "down by 3";
        EXPECT_LT(worst[2], 0.5 * 3e-4) << "down by 6";
        std::printf("[ measured ] a 997 Hz tone at 0.5 down to 16 kHz, float at economy: peak departure from the "
                    "delayed sine %.2e by 2, %.2e by 3, %.2e by 6\n",
                    worst[0], worst[1], worst[2]);
    }

} // namespace
