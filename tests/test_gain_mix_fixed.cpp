/// @file test_gain_mix_fixed.cpp
/// @brief `gain` and `mix` in q15, q31 and Q4.27: each sample one rounding of its exact product
/// or sum, the ramps CAT-GAIN-002's and CAT-MIX-002's in integers, and the generic harness.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/detail/log_domain.h"
#include "catenae/gain.h"
#include "catenae/mix.h"
#include "catenae/sample_traits.h"
#include "catenae_test/harness.h"

namespace {

    namespace cd = catenae::detail;

    template <typename T>
    class gain_mix_formats : public ::testing::Test {};

    using formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(gain_mix_formats, formats, );

    /// floor(n / d), d > 0: the test's own, independent of the library's shifts.
    std::int64_t floor_div(std::int64_t n, std::int64_t d) {
        return n >= 0 ? n / d : -((-n + d - 1) / d);
    }

    /// v saturated to V.
    template <typename V>
    V saturate(std::int64_t v) {
        const auto lo = static_cast<std::int64_t>(std::numeric_limits<V>::min());
        const auto hi = static_cast<std::int64_t>(std::numeric_limits<V>::max());
        return static_cast<V>(v < lo ? lo : (v > hi ? hi : v));
    }

    constexpr std::int64_t k_unity = 134217728; ///< 1.0 in Q4.27

    /// x g / 2^27, rounded half up and saturated: the product CAT-GAIN-005 names.
    template <typename V>
    V product(V x, std::int32_t g) {
        return saturate<V>(floor_div(static_cast<std::int64_t>(x) * g + k_unity / 2, k_unity));
    }

    /// A level in Q4.27, rounded.
    std::int32_t q4_27(double level) {
        return static_cast<std::int32_t>(level * static_cast<double>(k_unity) + (level < 0.0 ? -0.5 : 0.5));
    }

    /// Runs `stage` over `in` from `st`, in place of nothing: the output.
    template <typename Stage, typename V>
    std::vector<V> run(const Stage& stage, typename Stage::state& st, const std::vector<V>& in, std::size_t out_ch,
                       std::size_t in_ch) {
        std::vector<V>               out(in.size() / in_ch * out_ch);
        catenae::no_workspace        ws{};
        const catenae::span<const V> from(in.data(), in.size());
        stage.run(st, ws, from, catenae::span<V>(out.data(), out.size()));
        return out;
    }

    // ---- gain ----

    // @relation(CAT-GAIN-005, scope=function)
    TYPED_TEST(gain_mix_formats, AGainAtUnityIsItsInputBitForBit) {
        using raw    = catenae::storage_t<TypeParam>;
        using gain_t = catenae::gain<TypeParam, 2>;
        const gain_t     g{cd::k_gain_one, 64};
        std::vector<raw> in = catenae_test::input_for<gain_t>(1000, 3);
        in[0]               = std::numeric_limits<raw>::min();
        in[1]               = std::numeric_limits<raw>::max();
        typename gain_t::state st{};
        g.reset(st);
        EXPECT_TRUE(catenae_test::bit_equal(run(g, st, in, 2, 2), in));
    }

    // @relation(CAT-GAIN-005, CAT-GAIN-001, scope=function)
    TYPED_TEST(gain_mix_formats, EveryGainSampleIsOneRoundingOfItsProduct) {
        using raw           = catenae::storage_t<TypeParam>;
        using gain_t        = catenae::gain<TypeParam, 2>;
        std::vector<raw> in = catenae_test::input_for<gain_t>(600, 7);
        in[0]               = std::numeric_limits<raw>::min();
        in[1]               = std::numeric_limits<raw>::max();
        for (const std::int32_t level :
             {q4_27(0.70710678), q4_27(-1.5), q4_27(3.25), q4_27(1e-7), std::int32_t{0},
              std::numeric_limits<std::int32_t>::max(), std::numeric_limits<std::int32_t>::min()}) {
            const gain_t           g{level, 32};
            typename gain_t::state st{};
            g.reset(st);
            const std::vector<raw> out = run(g, st, in, 2, 2);
            std::size_t            bad = 0;
            for (std::size_t i = 0; i < in.size(); ++i) {
                bad += out[i] == product(in[i], level) ? 0u : 1u;
            }
            EXPECT_EQ(bad, 0u) << level;
            // In place, the same.
            std::vector<raw>      buffer = in;
            catenae::no_workspace ws{};
            g.reset(st);
            g.run(st, ws, catenae::span<const raw>(buffer.data(), buffer.size()),
                  catenae::span<raw>(buffer.data(), buffer.size()));
            EXPECT_TRUE(catenae_test::bit_equal(buffer, out)) << level;
        }
    }

    // @relation(CAT-GAIN-005, CAT-GAIN-002, scope=function)
    TYPED_TEST(gain_mix_formats, AGainRampIsTheFormulaInIntegersAndEndsOnItsGoal) {
        using raw                 = catenae::storage_t<TypeParam>;
        using gain_t              = catenae::gain<TypeParam, 1>;
        constexpr std::uint32_t r = 37;
        const raw               x = static_cast<raw>(std::numeric_limits<raw>::max() / 3);
        for (const auto& [a, b] : std::array<std::array<std::int32_t, 2>, 3>{
                 {{q4_27(1.0), q4_27(0.001)}, {q4_27(-2.0), q4_27(15.9)}, {q4_27(0.5), q4_27(0.5) + 5}}}) {
            gain_t                 g{a, r};
            typename gain_t::state st{};
            g.reset(st);
            g.set_design(g.design().with_level(b));
            const std::vector<raw> out  = run(g, st, std::vector<raw>(r + 10, x), 1, 1);
            const std::int64_t     step = (static_cast<std::int64_t>(b) - a) / static_cast<std::int64_t>(r);
            std::int64_t           last = a;
            for (std::uint32_t k = 1; k <= r + 10; ++k) {
                const std::int64_t level = k <= r ? b - step * static_cast<std::int64_t>(r - k) : b;
                EXPECT_EQ(out[k - 1], product(x, static_cast<std::int32_t>(level)))
                    << a << " to " << b << ", frame " << k;
                EXPECT_TRUE(b >= a ? level >= last : level <= last) << "monotonic, frame " << k;
                last = level;
            }
            EXPECT_EQ(st.current, b);
            EXPECT_EQ(st.remaining, 0u);
        }
    }

    // @relation(CAT-GAIN-003, scope=function)
    TYPED_TEST(gain_mix_formats, AGainRampIsTheSameInAnyChunking) {
        using raw    = catenae::storage_t<TypeParam>;
        using gain_t = catenae::gain<TypeParam, 2>;
        gain_t                 g{q4_27(0.25), 500};
        const auto             in = catenae_test::input_for<gain_t>(2000, 11);
        typename gain_t::state whole{};
        g.reset(whole);
        g.set_design(g.design().with_level(q4_27(-3.0)));
        const std::vector<raw> want = run(g, whole, in, 2, 2);
        for (const std::uint32_t seed : {1u, 2u, 3u}) {
            typename gain_t::state st{};
            g.set_design(g.design().with_level(q4_27(0.25)));
            g.reset(st);
            g.set_design(g.design().with_level(q4_27(-3.0)));
            std::vector<raw> got;
            std::size_t      at = 0;
            for (const std::size_t n : catenae_test::chunks(2000, 97, seed)) {
                const std::vector<raw> part(in.begin() + static_cast<std::ptrdiff_t>(at * 2),
                                            in.begin() + static_cast<std::ptrdiff_t>((at + n) * 2));
                const std::vector<raw> o = run(g, st, part, 2, 2);
                got.insert(got.end(), o.begin(), o.end());
                at += n;
            }
            EXPECT_TRUE(catenae_test::bit_equal(got, want)) << seed;
        }
    }

    // @relation(CAT-GAIN-003, scope=function)
    TYPED_TEST(gain_mix_formats, AGainPassesTheGenericHarness) {
        const catenae::gain<TypeParam, 2> g{q4_27(0.6), 40};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(g));
        EXPECT_TRUE(catenae_test::counts_are_exact(g));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(g, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(g));
    }

    // ---- mix ----

    /// The FIR datapath's dot product, the test's own: q15's exact sum, or each 32-bit product
    /// floored to 45 fraction bits; then one rounding, half up, by 14 bits, saturated.
    template <typename V, typename C>
    V dot(const C* row, const V* frame, std::size_t n) {
        std::int64_t acc = 0;
        for (std::size_t i = 0; i < n; ++i) {
            const std::int64_t p = static_cast<std::int64_t>(frame[i]) * row[i];
            acc += sizeof(V) == 2 ? p : floor_div(p, 65536);
        }
        return saturate<V>(floor_div(acc + 8192, 16384));
    }

    /// A 3 x 2 matrix with every coefficient distinct, in the format's coefficients.
    template <typename S>
    typename catenae::mix<S, 3, 2>::matrix_type distinct_matrix() {
        using traits = catenae::sample_traits<catenae::storage_t<S>>;
        return {traits::make_coeff(0.5),  traits::make_coeff(-0.25), traits::make_coeff(0.75),
                traits::make_coeff(1.25), traits::make_coeff(-1.75), traits::make_coeff(0.01)};
    }

    // @relation(CAT-MIX-004, CAT-MIX-001, scope=function)
    TYPED_TEST(gain_mix_formats, EachMixOutputIsItsRowsDotProductRoundedOnce) {
        using raw                           = catenae::storage_t<TypeParam>;
        using mix_t                         = catenae::mix<TypeParam, 3, 2>;
        const typename mix_t::matrix_type m = distinct_matrix<TypeParam>();
        const mix_t                       mx{m, 16};
        std::vector<raw>                  in = catenae_test::input_for<mix_t>(800, 5);
        in[0] = in[1] = in[2] = std::numeric_limits<raw>::max(); // 1.25 + 0.75 + 0.5 saturates
        in[3] = in[4] = in[5] = std::numeric_limits<raw>::min();
        typename mix_t::state st{};
        mx.reset(st);
        const std::vector<raw> out = run(mx, st, in, 2, 3);
        std::size_t            bad = 0;
        for (std::size_t f = 0; f < 800; ++f) {
            for (std::size_t o = 0; o < 2; ++o) {
                bad += out[f * 2 + o] == dot(m.data() + o * 3, in.data() + f * 3, 3) ? 0u : 1u;
            }
        }
        EXPECT_EQ(bad, 0u);
        EXPECT_EQ(out[0], std::numeric_limits<raw>::max());
    }

    // @relation(CAT-MIX-004, CAT-MIX-002, scope=function)
    TYPED_TEST(gain_mix_formats, AMixRampIsTheFormulaInIntegersAndEndsOnItsGoal) {
        using raw                           = catenae::storage_t<TypeParam>;
        using mix_t                         = catenae::mix<TypeParam, 3, 2>;
        using coeff                         = typename mix_t::coefficient_type;
        constexpr std::uint32_t           r = 23;
        const typename mix_t::matrix_type a = distinct_matrix<TypeParam>();
        typename mix_t::matrix_type       b{};
        for (std::size_t k = 0; k < b.size(); ++k) {
            b[k] = static_cast<coeff>(-a[k] / 2 + static_cast<coeff>(k));
        }
        mix_t                 mx{a, r};
        typename mix_t::state st{};
        mx.reset(st);
        mx.set_design(mx.design().with_matrix(b));
        const std::vector<raw> in  = catenae_test::input_for<mix_t>(r + 5, 9);
        const std::vector<raw> out = run(mx, st, in, 2, 3);
        for (std::uint32_t k = 1; k <= r + 5; ++k) {
            std::array<coeff, 6> now{};
            for (std::size_t j = 0; j < 6; ++j) {
                const std::int64_t step = (static_cast<std::int64_t>(b[j]) - a[j]) / static_cast<std::int64_t>(r);
                now[j] = static_cast<coeff>(k <= r ? b[j] - step * static_cast<std::int64_t>(r - k) : b[j]);
            }
            for (std::size_t o = 0; o < 2; ++o) {
                EXPECT_EQ(out[(k - 1) * 2 + o], dot(now.data() + o * 3, in.data() + (k - 1) * 3, 3)) << "frame " << k;
            }
        }
        EXPECT_TRUE(st.current == b);
    }

    // @relation(CAT-MIX-002, scope=function)
    TYPED_TEST(gain_mix_formats, AMixPassesTheGenericHarness) {
        const catenae::mix<TypeParam, 3, 2> mx{distinct_matrix<TypeParam>(), 40};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(mx));
        EXPECT_TRUE(catenae_test::counts_are_exact(mx));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(mx, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(mx));
    }

    // @relation(CAT-MIX-004, scope=function)
    TEST(mix_fixed, ItsCoefficientsAreItsFirDatapaths) {
        static_assert(std::is_same<catenae::mix<catenae::q15, 2, 1>::coefficient_type, std::int16_t>::value, "Q1.14");
        static_assert(std::is_same<catenae::mix<catenae::q31, 2, 1>::coefficient_type, std::int32_t>::value, "Q1.30");
        static_assert(std::is_same<catenae::mix<catenae::q4_27, 2, 1>::coefficient_type, std::int32_t>::value, "Q1.30");
        // A stereo pair to mono at one half each is their mean, rounded half up.
        const catenae::mix<catenae::q31, 2, 1>  half{{catenae::sample_traits<std::int32_t>::make_coeff(0.5),
                                                      catenae::sample_traits<std::int32_t>::make_coeff(0.5)},
                                                    0};
        catenae::mix<catenae::q31, 2, 1>::state st{};
        half.reset(st);
        const std::vector<std::int32_t> out = run(half, st, std::vector<std::int32_t>{3, 4, -3, -4, 1000, 1001}, 1, 2);
        EXPECT_EQ(out, (std::vector<std::int32_t>{4, -3, 1001}));
    }

} // namespace
