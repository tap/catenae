/// @file test_bridge.cpp
/// @brief bridge's contract: the machine is the card's formula, the rows the design's, and the
/// published numbers hold (CAT-BRIDGE-001 to 003).
// Copyright 2026 Timothy Place and the catenae contributors
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/bridge.h"
#include "catenae/chain.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::ratio_t;

    template <typename T>
    class bridge_formats : public ::testing::Test {};
    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(bridge_formats, formats, );

    using up   = ratio_t<160, 147>;
    using down = ratio_t<147, 160>;

    /// x through the stage from rest in calls of `chunk` frames.
    template <typename Stage, typename V>
    std::vector<V> run_stage(const std::vector<V>& x, std::size_t chunk) {
        constexpr std::size_t ch = Stage::input_port::channels;
        const Stage           stage{};
        const auto            st = std::make_unique<typename Stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<Stage>::reset(stage, *st);
        const std::size_t frames = x.size() / ch;
        std::vector<V>    y(Stage::outputs_from_rest(frames) * ch);
        std::size_t       done = 0;
        std::size_t       made = 0;
        while (done < frames) {
            const std::size_t n    = std::min(chunk, frames - done);
            const std::size_t outs = Stage::outputs_for(*st, n);
            made += stage.run(*st, ws, catenae::span<const V>(x.data() + done * ch, n * ch),
                              catenae::span<V>(y.data() + made * ch, outs * ch));
            done += n;
        }
        EXPECT_EQ(made * ch, y.size());
        return y;
    }

    /// Noise at half of full scale, so no format saturates.
    template <typename S>
    std::vector<catenae::storage_t<S>> noise(std::size_t values, std::uint32_t seed) {
        using v = catenae::storage_t<S>;
        catenae_test::signal s(seed);
        std::vector<v>       out(values);
        for (v& x : out) {
            if constexpr (std::is_floating_point<v>::value) {
                x = static_cast<v>(0.5 * s.next<double>());
            }
            else {
                x = static_cast<v>(s.next<v>() / 2);
            }
        }
        return out;
    }

    /// The card's formula in double over the full table, the window oldest sample first: output n
    /// dots phase (n M) mod L against x[floor(n M / L) - T + 1 ...], x[< 0] = 0.
    template <typename Stage>
    std::vector<double> formula(const std::vector<double>& x, std::size_t ch) {
        constexpr std::size_t l       = Stage::rate_ratio.up;
        constexpr std::size_t m       = Stage::rate_ratio.down;
        constexpr std::size_t t       = Stage::row_length();
        const std::size_t     frames  = x.size() / ch;
        const std::size_t     outputs = Stage::outputs_from_rest(frames);
        std::vector<double>   y(outputs * ch);
        for (std::size_t n = 0; n < outputs; ++n) {
            const std::size_t phase  = (n * m) % l;
            const std::size_t newest = n * m / l;
            for (std::size_t c = 0; c < ch; ++c) {
                double acc = 0.0;
                for (std::size_t k = 0; k < t; ++k) {
                    const std::size_t back = t - 1 - k; // tap k reads the sample `back` before the newest
                    const double      v    = newest >= back ? x[(newest - back) * ch + c] : 0.0;
                    acc += v * Stage::coefficient(phase, k);
                }
                y[n * ch + c] = acc;
            }
        }
        return y;
    }

    template <typename Ratio, typename Profile, std::size_t Ch>
    void is_the_formula(double float_bound) {
        using f64                      = catenae::basic_bridge<double, Ch, Ratio, Profile>;
        using f32                      = catenae::basic_bridge<float, Ch, Ratio, Profile>;
        const std::vector<double> x    = noise<double>(700 * Ch, 7u);
        const std::vector<double> want = formula<f64>(x, Ch);
        const std::vector<double> got  = run_stage<f64>(x, 37);
        ASSERT_EQ(got.size(), want.size());
        EXPECT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(double)), 0)
            << Ratio::up << "/" << Ratio::down << " in double";
        std::vector<float> xf(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            xf[i] = static_cast<float>(x[i]);
        }
        const std::vector<float> yf = run_stage<f32>(xf, 41);
        double                   e  = 0.0;
        for (std::size_t i = 0; i < yf.size(); ++i) {
            e = std::max(e, std::fabs(static_cast<double>(yf[i]) - want[i]));
        }
        EXPECT_LE(e, float_bound) << Ratio::up << "/" << Ratio::down << " in float";
    }

    // Verifies CAT-BRIDGE-001.
    TEST(bridge, TheMachineIsTheFormula) {
        is_the_formula<up, catenae::economy, 2>(1e-6);
        is_the_formula<down, catenae::economy, 1>(1e-6);
        is_the_formula<up, catenae::transparent, 1>(1e-6);
        is_the_formula<down, catenae::super_economy, 2>(1e-6);
    }

    template <typename S, typename Ratio, typename Profile>
    void rows_are_the_design() {
        using stage             = catenae::basic_bridge<S, 1, Ratio, Profile>;
        using design            = typename stage::design;
        constexpr std::size_t l = Ratio::up;
        constexpr std::size_t t = stage::row_length();
        constexpr std::size_t r = stage::stored_rows();
        static_assert(r == (l + 1) / 2 && t == design::taps_per_phase, "the stored half, T taps a row");
        for (std::size_t p = 0; p < l; ++p) {
            double sum = 0.0;
            for (std::size_t k = 0; k < t; ++k) {
                const auto c = stage::coefficient(p, k);
                if (p >= r) {
                    EXPECT_EQ(c, stage::coefficient(l - 1 - p, t - 1 - k)) << "phase " << p << ", tap " << k;
                }
                else if (std::is_same<S, double>::value) {
                    EXPECT_EQ(static_cast<double>(c), design::rows[p * t + k]) << "phase " << p << ", tap " << k;
                }
                sum += static_cast<double>(c);
            }
            if constexpr (!std::is_floating_point<catenae::storage_t<S>>::value) {
                using coeff_traits = catenae::sample_traits<catenae::storage_t<S>>;
                EXPECT_EQ(sum, static_cast<double>(coeff_traits::coeff_scale)) << "phase " << p << " sums to unity";
            }
            else {
                EXPECT_NEAR(sum, 1.0, 1e-6) << "phase " << p;
            }
        }
    }

    template <typename S, typename Ratio, typename Profile>
    void dc_is_full_scale() {
        using stage                = catenae::basic_bridge<S, 2, Ratio, Profile>;
        using v                    = catenae::storage_t<S>;
        const v               full = std::is_floating_point<v>::value ? v(1) : std::numeric_limits<v>::max();
        const std::vector<v>  x(2 * 600, full);
        const std::vector<v>  y    = run_stage<stage>(x, 53);
        constexpr std::size_t skip = stage::row_length() * 2; // past the window's fill
        for (std::size_t i = skip * 2; i < y.size(); ++i) {
            if constexpr (std::is_floating_point<v>::value) {
                EXPECT_NEAR(static_cast<double>(y[i]), 1.0, 1e-6) << i;
            }
            else {
                EXPECT_EQ(y[i], full) << i;
            }
        }
    }

    // Verifies CAT-BRIDGE-002.
    TYPED_TEST(bridge_formats, TheRowsAreTheDesigns) {
        rows_are_the_design<TypeParam, up, catenae::economy>();
        rows_are_the_design<TypeParam, down, catenae::economy>();
        rows_are_the_design<TypeParam, up, catenae::transparent>();
        rows_are_the_design<TypeParam, down, catenae::transparent>();
        dc_is_full_scale<TypeParam, up, catenae::balanced>();
        dc_is_full_scale<TypeParam, down, catenae::super_economy>();
    }

    template <typename Stage>
    void the_generic_tests_pass() {
        const Stage stage{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage));
    }

    // Verifies CAT-BRIDGE-001.
    // Verifies CAT-BRIDGE-003.
    TYPED_TEST(bridge_formats, ItKeepsTheStageContract) {
        the_generic_tests_pass<catenae::basic_bridge_to_48k<TypeParam, 2>>();
        the_generic_tests_pass<catenae::basic_bridge_to_44k1<TypeParam, 2>>();
        the_generic_tests_pass<catenae::basic_bridge_to_48k<TypeParam, 1, catenae::transparent, 0>>();
        the_generic_tests_pass<catenae::basic_bridge_to_44k1<TypeParam, 1, catenae::super_economy, 5>>();
        using u = catenae::stage_traits<catenae::basic_bridge_to_48k<TypeParam, 2>>;
        using d = catenae::stage_traits<catenae::basic_bridge_to_44k1<TypeParam, 2>>;
        static_assert(u::input_group == 147 && u::max_lead == (catenae::ratio{146, 147}) && u::output_quantum == 1
                          && u::has_exact_latency,
                      "up: groups of 147, a lead of 146/147, single frames");
        static_assert(d::input_group == 160 && d::max_lead == (catenae::ratio{159, 160})
                          && d::max_shortfall == (catenae::ratio{0, 1}),
                      "down: groups of 160");
        // (L T - 1) / (2 M): economy up, 160 38 - 1 over 294; transparent down, 147 184 - 1 over 320.
        static_assert(catenae::basic_bridge_to_48k<TypeParam, 2>::exact_latency == (catenae::ratio{6079, 294}),
                      "economy up's latency");
        static_assert(catenae::basic_bridge_to_44k1<TypeParam, 1, catenae::transparent>::exact_latency
                          == (catenae::ratio{27047, 320}),
                      "transparent down's latency");
        static_assert(catenae::basic_bridge_to_48k<TypeParam, 2>::macs_per_superblock() == 160u * 38u,
                      "T multiplies an output");
        static_assert(std::is_same<catenae::bridge_to_44k1<2>, catenae::bridge<2, down>>::value
                          && std::is_same<catenae::bridge_to_48k_q15<1, catenae::balanced>,
                                          catenae::bridge_q15<1, up, catenae::balanced>>::value,
                      "the aliases name the general form");
    }

    template <typename Ratio, typename Profile>
    void impulse_is_centred_on_the_latency() {
        using stage = catenae::basic_bridge<double, 1, Ratio, Profile>;
        std::vector<double> x(4 * stage::row_length() * Ratio::down / Ratio::up + 200, 0.0);
        x[0]                         = 1.0;
        const std::vector<double> y  = run_stage<stage>(x, 64);
        double                    m0 = 0.0;
        double                    m1 = 0.0;
        for (std::size_t n = 0; n < y.size(); ++n) {
            m0 += y[n];
            m1 += static_cast<double>(n) * y[n];
        }
        const double latency =
            static_cast<double>(stage::exact_latency.up) / static_cast<double>(stage::exact_latency.down);
        EXPECT_NEAR(m1 / m0, latency, 0.5) << Ratio::up << "/" << Ratio::down;
        EXPECT_FLOAT_EQ(stage{}.latency().nominal, static_cast<float>(latency));
    }

    template <typename S, typename Ratio, typename Profile>
    void silent_after_the_tail() {
        using stage = catenae::basic_bridge<S, 2, Ratio, Profile>;
        using v     = catenae::storage_t<S>;
        const stage           s{};
        const auto            st = std::make_unique<typename stage::state>();
        catenae::no_workspace ws{};
        s.reset(*st);
        const std::vector<v> x = noise<S>(2 * 333, 11u);
        std::vector<v>       y(stage::max_outputs_for(333 + s.tail_frames() + 400) * 2);
        std::size_t          made =
            s.run(*st, ws, catenae::span<const v>(x.data(), x.size()), catenae::span<v>(y.data(), y.size()));
        const std::vector<v> zeros(2 * (s.tail_frames() + 400), v{0});
        const std::size_t    tail = stage::outputs_for(*st, s.tail_frames());
        made += s.run(*st, ws, catenae::span<const v>(zeros.data(), 2 * s.tail_frames()),
                      catenae::span<v>(y.data() + made * 2, y.size() - made * 2));
        EXPECT_GE(made, tail);
        const std::size_t after = s.run(*st, ws, catenae::span<const v>(zeros.data(), 2 * 400),
                                        catenae::span<v>(y.data() + made * 2, y.size() - made * 2));
        for (std::size_t i = made * 2; i < (made + after) * 2; ++i) {
            EXPECT_EQ(y[i], v{0}) << "output " << i / 2 << " after the tail";
        }
        EXPECT_EQ(s.flush_residue(), 0.0f);
        EXPECT_EQ(s.practical_tail_frames(), s.tail_frames());
        EXPECT_EQ(s.tail_frames(), stage::row_length());
    }

    // Verifies CAT-BRIDGE-003.
    TEST(bridge, TheLatencyAndTheTailAreTheCards) {
        impulse_is_centred_on_the_latency<up, catenae::economy>();
        impulse_is_centred_on_the_latency<down, catenae::economy>();
        impulse_is_centred_on_the_latency<up, catenae::transparent>();
        impulse_is_centred_on_the_latency<down, catenae::transparent>();
        silent_after_the_tail<double, up, catenae::balanced>();
        silent_after_the_tail<catenae::q15, down, catenae::economy>();
        silent_after_the_tail<float, down, catenae::transparent>();
    }

    template <typename S>
    void channels_are_alike() {
        using two              = catenae::basic_bridge_to_44k1<S, 2>;
        using one              = catenae::basic_bridge_to_44k1<S, 1>;
        using v                = catenae::storage_t<S>;
        const std::vector<v> a = noise<S>(500, 3u);
        const std::vector<v> b = noise<S>(500, 5u);
        std::vector<v>       both(1000);
        for (std::size_t i = 0; i < 500; ++i) {
            both[2 * i]     = a[i];
            both[2 * i + 1] = b[i];
        }
        const std::vector<v> y  = run_stage<two>(both, 29);
        const std::vector<v> ya = run_stage<one>(a, 31);
        const std::vector<v> yb = run_stage<one>(b, 17);
        ASSERT_EQ(y.size(), 2 * ya.size());
        for (std::size_t i = 0; i < ya.size(); ++i) {
            EXPECT_EQ(std::memcmp(&y[2 * i], &ya[i], sizeof(v)), 0) << i;
            EXPECT_EQ(std::memcmp(&y[2 * i + 1], &yb[i], sizeof(v)), 0) << i;
        }
    }

    // Verifies CAT-BRIDGE-001.
    TYPED_TEST(bridge_formats, EveryChannelIsAlike) {
        channels_are_alike<TypeParam>();
    }

} // namespace
