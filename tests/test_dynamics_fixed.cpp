/// @file test_dynamics_fixed.cpp
/// @brief The dynamics in q15, q31 and Q4.27 (C6): their designs' numbers in the cards'
/// formats, each stage against the double stage frame by frame, and the points where they are
/// exact: unity passes its input bit for bit, rest is reached exactly, no sample passes the ceiling.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/compressor.h"
#include "catenae/dynamics_design.h"
#include "catenae/expander.h"
#include "catenae/limiter.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "dynamics_tables.h"

namespace {

    template <typename T>
    class dynamics_fixed_formats : public ::testing::Test {};

    using formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(dynamics_fixed_formats, formats, );

    /// Under an emulator fewer frames: each runs the double stage's log and exp beside it.
#if defined(CATENAE_TEST_EMULATED)
    constexpr std::size_t k_frames = 4800;
#else
    constexpr std::size_t k_frames = 48000;
#endif

    constexpr double k_db_per_bit    = 6.0205999132796239042747778944899; // 20 log10 2
    constexpr double k_db_per_neper  = 8.6858896380650365530225783783321; // 20 / ln 10
    constexpr double k_q7_24         = 16777216.0;                        // 2^24
    const double     k_inf           = std::numeric_limits<double>::infinity();
    constexpr bool   k_print_measure = false; ///< true prints each comparison's worst, to pin it

    template <typename S>
    using raw = catenae::storage_t<S>;

    /// Full scale in S's units.
    template <typename S>
    double full_scale() {
        return std::ldexp(1.0, catenae::format_traits<S>::fraction_bits);
    }

    /// v in S, rounded and saturated.
    template <typename S>
    raw<S> to_raw(double v) {
        const double x  = std::nearbyint(v * full_scale<S>());
        const double lo = static_cast<double>(std::numeric_limits<raw<S>>::min());
        const double hi = static_cast<double>(std::numeric_limits<raw<S>>::max());
        return static_cast<raw<S>>(x < lo ? lo : (x > hi ? hi : x));
    }

    /// Programme-like input in full-scale units: noise whose level steps between `loud` and quiet
    /// every `hop` frames, the right channel half the left plus its own noise.
    std::vector<double> bursts(std::size_t frames, std::size_t hop, std::uint32_t seed, double loud) {
        catenae_test::signal s(seed);
        std::vector<double>  v(2 * frames);
        for (std::size_t f = 0; f < frames; ++f) {
            const double level = (f / hop) % 3 == 0 ? loud : ((f / hop) % 3 == 1 ? 0.05 : 0.0008);
            const double a     = level * s.next<double>();
            v[2 * f]           = a;
            v[2 * f + 1]       = 0.5 * a + 0.1 * level * s.next<double>();
        }
        return v;
    }

    /// One call of a stage over all of `in`, from reset.
    template <typename Stage, typename V>
    std::vector<V> run_once(const Stage& stage, const std::vector<V>& in, typename Stage::state& st) {
        catenae::stage_traits<Stage>::reset(stage, st);
        typename Stage::workspace ws{};
        std::vector<V>            out(in.size());
        static_cast<void>(stage.run(st, ws, catenae::span<const V>(in), catenae::span<V>(out)));
        return out;
    }

    /// A detector's value in dB: the fixed state's bits, the floating one's nepers.
    template <typename St>
    auto applied(const St& s, int) -> decltype(static_cast<double>(s.reduced)) {
        return static_cast<double>(s.reduced);
    }

    template <typename St>
    auto applied(const St& s, long) -> decltype(static_cast<double>(s.released)) {
        return static_cast<double>(s.released);
    }

    /// How far a fixed stage is from the double one, frame by frame on the same samples: the
    /// detectors' values in dB, and an unclipped output in full scale.
    struct distance {
        double reduction_db = 0.0;
        double output       = 0.0;
    };

    template <typename S, typename Fixed, typename Exact>
    distance follow(const Fixed& fixed, const Exact& exact, const std::vector<double>& x, const char* what) {
        const double        k = full_scale<S>();
        std::vector<raw<S>> in(x.size());
        std::vector<double> ind(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            in[i]  = to_raw<S>(x[i]);
            ind[i] = static_cast<double>(in[i]) / k;
        }
        typename Fixed::state a{};
        typename Exact::state b{};
        catenae::stage_traits<Fixed>::reset(fixed, a);
        catenae::stage_traits<Exact>::reset(exact, b);
        catenae::no_workspace w{};
        std::array<raw<S>, 2> o{};
        std::array<double, 2> od{};
        const double          top = static_cast<double>(std::numeric_limits<raw<S>>::max()) / k;
        distance              d;
        for (std::size_t f = 0; f < x.size() / 2; ++f) {
            fixed.run(a, w, catenae::span<const raw<S>>(in.data() + 2 * f, 2), catenae::span<raw<S>>(o.data(), 2));
            exact.run(b, w, catenae::span<const double>(ind.data() + 2 * f, 2), catenae::span<double>(od.data(), 2));
            for (std::size_t c = 0; c < 2; ++c) {
                if (std::fabs(od[c]) < top) {
                    d.output = std::fmax(d.output, std::fabs(static_cast<double>(o[c]) / k - od[c]));
                }
            }
            const double fixed_db = applied(a, 0) / k_q7_24 * k_db_per_bit;
            const double exact_db = applied(b, 0) * k_db_per_neper;
            d.reduction_db        = std::fmax(d.reduction_db, std::fabs(fixed_db - exact_db));
        }
        if (k_print_measure) {
            std::printf("%s: reduction within %.3g dB, output within %.3g\n", what, d.reduction_db, d.output);
        }
        return d;
    }

    // ---- The designs ----

    // @relation(CAT-DYNAMICS-DESIGN-004, scope=function)
    TYPED_TEST(dynamics_fixed_formats, TheNumbersAreTheDoubleDesignsInTheCardsFormats) {
        const auto c = catenae::compressor_design<TypeParam>::from_spec({-20.0, 4.0, 6.0, 240.0, 4800.0, 6.0});
        ASSERT_TRUE(c.has_value());
        const auto& n = c->numbers();
        EXPECT_EQ(n.threshold, std::lround(-20.0 / k_db_per_bit * k_q7_24));
        EXPECT_EQ(n.half_knee, std::lround(3.0 / k_db_per_bit * k_q7_24));
        EXPECT_EQ(n.above, std::lround(0.75 * 1073741824.0));
        EXPECT_EQ(n.makeup, std::lround(6.0 / k_db_per_bit * k_q7_24));
        EXPECT_EQ(n.attack, std::lround(std::exp(-1.0 / 240.0) * 2147483648.0));
        EXPECT_EQ(n.release, std::lround(std::exp(-1.0 / 4800.0) * 2147483648.0));
        // The knee's mantissa and shift give t / (2W) in Q0.31: at t = W, one half.
        const std::int64_t w = 2 * static_cast<std::int64_t>(n.half_knee);
        EXPECT_GE(n.knee_inverse, 1073741824);
        EXPECT_NEAR(static_cast<double>((w * n.knee_inverse) >> n.knee_shift), 1073741824.0, 2.0);
        // A hard knee is zeros.
        const auto hard = catenae::compressor_design<TypeParam>::from_spec({-20.0, 2.0, 0.0, 0.0, 0.0, 0.0});
        ASSERT_TRUE(hard.has_value());
        EXPECT_EQ(hard->numbers().half_knee, 0);
        EXPECT_EQ(hard->numbers().knee_inverse, 0);
        EXPECT_EQ(hard->numbers().attack, 0); // instant: its complement is 2^31, the whole step
        // The limiter's ceiling is 2^T in the sample's units, rounded down.
        const auto l = catenae::limiter_design<TypeParam>::from_spec({-1.0, 2400.0});
        ASSERT_TRUE(l.has_value());
        const double t = static_cast<double>(std::lround(-1.0 / k_db_per_bit * k_q7_24)) / k_q7_24;
        EXPECT_EQ(l->numbers().ceiling, static_cast<std::int32_t>(std::floor(std::exp2(t) * full_scale<TypeParam>())));
        // The expander's R - 1 in Q16.16, and a gate at a ratio of infinity.
        const auto e = catenae::expander_design<TypeParam>::from_spec({-45.0, 4.0, 6.0, 40.0, 48.0, 2400, 4800.0});
        ASSERT_TRUE(e.has_value());
        EXPECT_EQ(e->numbers().below, 3 * 65536);
        EXPECT_EQ(e->numbers().range, std::lround(40.0 / k_db_per_bit * k_q7_24));
        EXPECT_EQ(e->numbers().hold, 2400u);
        const auto gate = catenae::expander_design<TypeParam>::from_spec({-45.0, k_inf, 0.0, 60.0, 0.0, 240, 480.0});
        ASSERT_TRUE(gate.has_value());
        EXPECT_EQ(gate->numbers().below, catenae::detail::k_dynamics_gate);
    }

    // @relation(CAT-DYNAMICS-DESIGN-004, CAT-DYNAMICS-DESIGN-002, scope=function)
    TYPED_TEST(dynamics_fixed_formats, MakeRefusesAMakeUpQ4_27CannotApplyAndACeilingBelowAnLsb) {
        using compressor = catenae::compressor_design<TypeParam>;
        EXPECT_TRUE(compressor::from_spec({-20.0, 4.0, 0.0, 0.0, 0.0, 24.08}).has_value());
        EXPECT_EQ(compressor::from_spec({-20.0, 4.0, 0.0, 0.0, 0.0, 24.09}).error(), catenae::status::out_of_range);
        EXPECT_TRUE(compressor::from_spec({-20.0, 4.0, 0.0, 0.0, 0.0, -200.0}).has_value());
        // A ceiling of 2^T is at least an LSB: just above one is made, just below refused.
        using limiter    = catenae::limiter_design<TypeParam>;
        const double lsb = -k_db_per_bit * catenae::format_traits<TypeParam>::fraction_bits;
        EXPECT_TRUE(limiter::from_spec({lsb + 0.01, 100.0}).has_value());
        EXPECT_EQ(limiter::from_spec({lsb - 0.01, 100.0}).error(), catenae::status::out_of_range);
        // The double design's refusals stand.
        EXPECT_EQ(compressor::from_spec({-20.0, 0.5, 0.0, 0.0, 0.0, 0.0}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(compressor::from_spec({-201.0, 4.0, 0.0, 0.0, 0.0, 0.0}).error(), catenae::status::out_of_range);
    }

    // @relation(CAT-DYNAMICS-DESIGN-003, scope=function)
    TYPED_TEST(dynamics_fixed_formats, FromTableAcceptsItsOwnNumbersAndRefusesTheOutOfRange) {
        const auto made = catenae::compressor_design<TypeParam>::from_spec({-18.0, 4.0, 6.0, 240.0, 4800.0, 6.0});
        ASSERT_TRUE(made.has_value());
        const auto again = catenae::compressor_design<TypeParam>::from_table(made->numbers());
        EXPECT_EQ(std::memcmp(&again.numbers(), &made->numbers(), sizeof(made->numbers())), 0);
        auto bad   = made->numbers();
        bad.makeup = 4 * 16777216; // 4 bits: Q4.27 cannot apply it
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(catenae::compressor_design<TypeParam>::from_table(bad)));
        bad        = made->numbers();
        bad.attack = -1;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(catenae::compressor_design<TypeParam>::from_table(bad)));
        auto l    = catenae::limiter_design<TypeParam>::from_spec({-1.0, 2400.0})->numbers();
        l.ceiling = 0;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(catenae::limiter_design<TypeParam>::from_table(l)));
        auto e = catenae::expander_design<TypeParam>::from_spec({-45.0, 4.0, 6.0, 40.0, 48.0, 2400, 4800.0})->numbers();
        e.range = 0;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(catenae::expander_design<TypeParam>::from_table(e)));
        // A knee whose foot is below -192 dB in bits, and one at it.
        bad           = made->numbers();
        bad.threshold = catenae::detail::k_dynamics_fixed_lowest + bad.half_knee - 1;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(catenae::compressor_design<TypeParam>::from_table(bad)));
        bad.threshold = catenae::detail::k_dynamics_fixed_lowest + bad.half_knee;
        static_cast<void>(catenae::compressor_design<TypeParam>::from_table(bad));
        l           = catenae::limiter_design<TypeParam>::from_spec({-1.0, 2400.0})->numbers();
        l.threshold = catenae::detail::k_dynamics_fixed_lowest - 1;
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(catenae::limiter_design<TypeParam>::from_table(l)));
    }

    /// |a - b| at most `tolerance`.
    bool near(std::int64_t a, std::int64_t b, std::int64_t tolerance) {
        return (a > b ? a - b : b - a) <= tolerance;
    }

    // @relation(CAT-DYNAMICS-DESIGN-003, CAT-DYNAMICS-DESIGN-004, scope=function)
    TEST(dynamics_fixed, TheQ31TablesAreWhatMakeGives) {
        // Exactly but for the one-poles and the ceiling, which another libm's exp may move by an LSB.
        const auto g = catenae::expander_design<catenae::q31>::from_spec({-50.0, 4.0, 6.0, 40.0, 48.0, 2400, 4800.0});
        const auto c = catenae::compressor_design<catenae::q31>::from_spec({-18.0, 4.0, 6.0, 240.0, 4800.0, 6.0});
        const auto l = catenae::limiter_design<catenae::q31>::from_spec({-1.0, 2400.0});
        ASSERT_TRUE(g.has_value() && c.has_value() && l.has_value());
        const auto& gt = example::gate_design_q31.numbers();
        const auto& gm = g->numbers();
        EXPECT_TRUE(gt.threshold == gm.threshold && gt.half_knee == gm.half_knee && gt.below == gm.below
                    && gt.knee_inverse == gm.knee_inverse && gt.knee_shift == gm.knee_shift && gt.range == gm.range
                    && gt.hold == gm.hold);
        EXPECT_TRUE(near(gt.attack, gm.attack, 1) && near(gt.release, gm.release, 1));
        const auto& ct = example::bus_design_q31.numbers();
        const auto& cm = c->numbers();
        EXPECT_TRUE(ct.threshold == cm.threshold && ct.half_knee == cm.half_knee && ct.above == cm.above
                    && ct.knee_inverse == cm.knee_inverse && ct.knee_shift == cm.knee_shift && ct.makeup == cm.makeup);
        EXPECT_TRUE(near(ct.attack, cm.attack, 1) && near(ct.release, cm.release, 1));
        const auto& lt = example::ceiling_design_q31.numbers();
        const auto& lm = l->numbers();
        EXPECT_EQ(lt.threshold, lm.threshold);
        EXPECT_TRUE(near(lt.ceiling, lm.ceiling, 1) && near(lt.release, lm.release, 1));
    }

    // ---- The compressor ----

    // @relation(CAT-COMPRESSOR-005, CAT-COMPRESSOR-001, scope=function)
    TYPED_TEST(dynamics_fixed_formats, TheCompressorFollowsTheDoubleOne) {
        const std::vector<double> x = bursts(k_frames, 2400, 3, 0.95);
        for (const catenae::compressor_spec& spec : {catenae::compressor_spec{-20.0, 4.0, 6.0, 240.0, 4800.0, 6.0},
                                                     catenae::compressor_spec{-30.0, 2.0, 0.0, 10.0, 2400.0, 0.0},
                                                     catenae::compressor_spec{-12.0, k_inf, 12.0, 48.0, 480.0, -3.0}}) {
            const auto f = catenae::compressor_design<TypeParam>::from_spec(spec);
            const auto d = catenae::compressor_design<double>::from_spec(spec);
            ASSERT_TRUE(f.has_value() && d.has_value());
            const distance got = follow<TypeParam>(catenae::compressor<TypeParam, 2>{*f},
                                                   catenae::compressor<double, 2>{*d}, x, "compressor");
            // Measured: 0.00059 dB and 7.7e-5 of full scale at worst (q15's 2.5 LSB), 48,000 frames.
            EXPECT_LE(got.reduction_db, 0.001) << spec.threshold_db;
            EXPECT_LE(got.output, 1e-4) << spec.threshold_db;
        }
    }

    // @relation(CAT-COMPRESSOR-001, scope=function)
    TYPED_TEST(dynamics_fixed_formats, BelowItsKneeWithNoMakeUpTheCompressorIsItsInput) {
        const auto design = catenae::compressor_design<TypeParam>::from_spec({-6.0, 4.0, 6.0, 48.0, 480.0, 0.0});
        ASSERT_TRUE(design.has_value());
        const catenae::compressor<TypeParam, 2> stage{*design};
        std::vector<raw<TypeParam>>             in(2 * 4000);
        catenae_test::signal                    s(5);
        for (auto& v : in) {
            v = to_raw<TypeParam>(0.3 * s.next<double>()); // below -10.46 dB, the knee from -9 dB
        }
        typename catenae::compressor<TypeParam, 2>::state st{};
        EXPECT_TRUE(catenae_test::bit_equal(run_once(stage, in, st), in));
        EXPECT_EQ(st.reduced, 0);
    }

    // @relation(CAT-COMPRESSOR-003, scope=function)
    TYPED_TEST(dynamics_fixed_formats, TheCompressorComesToRestExactly) {
        const auto design = catenae::compressor_design<TypeParam>::from_spec({-30.0, 8.0, 6.0, 48.0, 480.0, 0.0});
        ASSERT_TRUE(design.has_value());
        const catenae::compressor<TypeParam, 2> stage{*design};
        std::vector<raw<TypeParam>>             in(2 * 40000, raw<TypeParam>{0});
        for (std::size_t i = 0; i < 2 * 2000; ++i) {
            in[i] = to_raw<TypeParam>(i % 2 == 0 ? 0.9 : -0.9);
        }
        typename catenae::compressor<TypeParam, 2>::state st{};
        static_cast<void>(run_once(stage, in, st));
        EXPECT_EQ(st.held, 0);
        EXPECT_EQ(st.reduced, 0);
    }

    // ---- The expander ----

    // @relation(CAT-EXPANDER-005, CAT-EXPANDER-001, CAT-EXPANDER-002, scope=function)
    TYPED_TEST(dynamics_fixed_formats, TheExpanderAndTheGateFollowTheDoubleOnes) {
        const std::vector<double> x = bursts(k_frames, 2400, 7, 0.5);
        for (const catenae::expander_spec& spec : {catenae::expander_spec{-45.0, 4.0, 6.0, 40.0, 48.0, 2400, 4800.0},
                                                   catenae::expander_spec{-45.0, k_inf, 0.0, 60.0, 0.0, 240, 480.0},
                                                   catenae::expander_spec{-30.0, 1.5, 0.0, 12.0, 10.0, 0, 240.0}}) {
            const auto f = catenae::expander_design<TypeParam>::from_spec(spec);
            const auto d = catenae::expander_design<double>::from_spec(spec);
            ASSERT_TRUE(f.has_value() && d.has_value());
            const distance got =
                follow<TypeParam>(catenae::expander<TypeParam, 2>{*f}, catenae::expander<double, 2>{*d}, x, "expander");
            // Measured: 8.5e-5 dB and 1.6e-5 of full scale at worst (q15's half LSB).
            EXPECT_LE(got.reduction_db, 2e-4) << spec.ratio;
            EXPECT_LE(got.output, 3e-5) << spec.ratio;
        }
    }

    // @relation(CAT-EXPANDER-003, CAT-EXPANDER-001, CAT-EXPANDER-007, scope=function)
    TYPED_TEST(dynamics_fixed_formats, TheExpanderStartsClosedAndOpenIsItsInput) {
        const auto design = catenae::expander_design<TypeParam>::from_spec({-40.0, 4.0, 0.0, 30.0, 10.0, 100, 2400.0});
        ASSERT_TRUE(design.has_value());
        const catenae::expander<TypeParam, 2>           stage{*design};
        typename catenae::expander<TypeParam, 2>::state st{};
        stage.reset(st);
        EXPECT_EQ(st.reduced, design->numbers().range);
        // Loud: it opens, comes to rest at 0, and from there is its input.
        std::vector<raw<TypeParam>> in(2 * 6000);
        catenae_test::signal        s(9);
        for (auto& v : in) {
            v = to_raw<TypeParam>(0.5 + 0.2 * s.next<double>()); // above -10 dB, always
        }
        catenae::no_workspace       ws{};
        std::vector<raw<TypeParam>> out(in.size());
        stage.run(st, ws, catenae::span<const raw<TypeParam>>(in.data(), 2 * 3000),
                  catenae::span<raw<TypeParam>>(out.data(), 2 * 3000));
        EXPECT_EQ(st.reduced, 0);
        stage.run(st, ws, catenae::span<const raw<TypeParam>>(in.data() + 2 * 3000, 2 * 3000),
                  catenae::span<raw<TypeParam>>(out.data() + 2 * 3000, 2 * 3000));
        EXPECT_TRUE(std::equal(out.begin() + 2 * 3000, out.end(), in.begin() + 2 * 3000));
        // Quiet: it holds its 100 frames, then begins to close.
        const std::vector<raw<TypeParam>> quiet(2 * 101, to_raw<TypeParam>(0.001));
        std::vector<raw<TypeParam>>       q(quiet.size());
        stage.run(st, ws, catenae::span<const raw<TypeParam>>(quiet.data(), 2 * 100),
                  catenae::span<raw<TypeParam>>(q.data(), 2 * 100));
        EXPECT_EQ(st.held, 0);
        EXPECT_EQ(st.hold, 0u);
        stage.run(st, ws, catenae::span<const raw<TypeParam>>(quiet.data(), 2),
                  catenae::span<raw<TypeParam>>(q.data(), 2));
        EXPECT_GT(st.held, 0);
    }

    // At a ratio of infinity the static curve steps from 0 to the range at T + W/2: a level within
    // rounding of the step settles on one side or the other, never between, and one clear of it on
    // its own side. A gate at T = -6 dB with a range of 12 dB, hard and with a knee of 10 dB, so
    // that q15's output resolves the gain; 16 LSBs either side of the step's magnitude, and 0.1 dB
    // clear of it.
    // @relation(CAT-EXPANDER-008, scope=function)
    TYPED_TEST(dynamics_fixed_formats, AGatesStepFallsOnEitherSideWithinRounding) {
        using word = raw<TypeParam>;
        for (const double w : {0.0, 10.0}) {
            const auto design = catenae::expander_design<TypeParam>::from_spec({-6.0, k_inf, w, 12.0, 1.0, 0, 1.0});
            ASSERT_TRUE(design.has_value());
            const catenae::expander<TypeParam, 2> stage{*design};
            const auto                            settled_at = [&](word a) {
                std::vector<word> in(2 * 4000);
                for (std::size_t f = 0; f < 4000; ++f) {
                    in[2 * f]     = f % 2 == 0 ? a : static_cast<word>(-a);
                    in[2 * f + 1] = static_cast<word>(a / 4);
                }
                typename catenae::expander<TypeParam, 2>::state st{};
                const std::vector<word>                         out = run_once(stage, in, st);
                return 20.0 * std::log10(std::fabs(static_cast<double>(out[2 * 3999])) / static_cast<double>(a));
            };
            const double step = -6.0 + w / 2.0;
            const word   at   = to_raw<TypeParam>(std::pow(10.0, step / 20.0));
            for (int k = -16; k <= 16; ++k) {
                const double g = settled_at(static_cast<word>(at + k));
                // Measured within 0.002 dB of a side: q15's LSB at -18 dBFS.
                EXPECT_TRUE(std::fabs(g) < 0.01 || std::fabs(g + 12.0) < 0.01)
                    << "at " << k << " LSBs from the step (W " << w << "): " << g << " dB";
            }
            EXPECT_NEAR(settled_at(to_raw<TypeParam>(std::pow(10.0, (step + 0.1) / 20.0))), 0.0, 0.01);
            EXPECT_NEAR(settled_at(to_raw<TypeParam>(std::pow(10.0, (step - 0.1) / 20.0))), -12.0, 0.01);
        }
    }

    // ---- The limiter ----

    // @relation(CAT-LIMITER-005, CAT-LIMITER-001, scope=function)
    TYPED_TEST(dynamics_fixed_formats, TheLimiterFollowsTheDoubleOne) {
        const std::vector<double> x = bursts(k_frames, 2400, 11, 0.98);
        for (const catenae::limiter_spec& spec :
             {catenae::limiter_spec{-6.0, 2400.0}, catenae::limiter_spec{-1.0, 48.0}}) {
            const auto f = catenae::limiter_design<TypeParam>::from_spec(spec);
            const auto d = catenae::limiter_design<double>::from_spec(spec);
            ASSERT_TRUE(f.has_value() && d.has_value());
            const distance got = follow<TypeParam>(catenae::limiter<TypeParam, 2, 48>{*f},
                                                   catenae::limiter<double, 2, 48>{*d}, x, "limiter");
            // Measured: 0.0037 dB, a step of each grid (2^-12 bit, 0.0015 dB; 2^-12 neper, 0.0021
            // dB), and 3.3e-4 of full scale at worst.
            EXPECT_LE(got.reduction_db, 0.004) << spec.threshold_db;
            EXPECT_LE(got.output, 4e-4) << spec.threshold_db;
        }
    }

    // @relation(CAT-LIMITER-005, CAT-LIMITER-002, scope=function)
    TYPED_TEST(dynamics_fixed_formats, NoFixedSampleExceedsTheCeiling) {
        const auto design = catenae::limiter_design<TypeParam>::from_spec({-3.0, 480.0});
        ASSERT_TRUE(design.has_value());
        const catenae::limiter<TypeParam, 2, 32> stage{*design};
        // As hot as the format holds: full scale in q15 and q31, eight times it in Q4.27.
        const double                hot = catenae::format_traits<TypeParam>::fraction_bits == 27 ? 8.0 : 1.0;
        const std::vector<double>   x   = bursts(k_frames, 700, 13, hot);
        std::vector<raw<TypeParam>> in(x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            in[i] = to_raw<TypeParam>(x[i]);
        }
        typename catenae::limiter<TypeParam, 2, 32>::state st{};
        const std::vector<raw<TypeParam>>                  out     = run_once(stage, in, st);
        const std::int32_t                                 ceiling = design->numbers().ceiling;
        std::int32_t                                       peak    = 0;
        for (const raw<TypeParam> v : out) {
            peak = std::max(peak, std::abs(static_cast<std::int32_t>(v)));
        }
        EXPECT_LE(peak, ceiling);
        EXPECT_GT(peak, ceiling - ceiling / 64); // it reaches the ceiling, not well under it
    }

    // @relation(CAT-LIMITER-003, scope=function)
    TYPED_TEST(dynamics_fixed_formats, BelowItsThresholdTheFixedLimiterIsADelay) {
        const auto design = catenae::limiter_design<TypeParam>::from_spec({-1.0, 480.0});
        ASSERT_TRUE(design.has_value());
        const catenae::limiter<TypeParam, 2, 16> stage{*design};
        std::vector<raw<TypeParam>>              in(2 * 3000);
        catenae_test::signal                     s(15);
        for (auto& v : in) {
            v = to_raw<TypeParam>(0.8 * s.next<double>()); // below -1.94 dB
        }
        typename catenae::limiter<TypeParam, 2, 16>::state st{};
        const std::vector<raw<TypeParam>>                  out = run_once(stage, in, st);
        for (std::size_t i = 0; i < 2 * 16; ++i) {
            EXPECT_EQ(out[i], raw<TypeParam>{0});
        }
        EXPECT_TRUE(std::equal(out.begin() + 2 * 16, out.end(), in.begin()));
    }

    // After a lower threshold is set, the window still holds the old design's reductions (none,
    // here) and its mean reaches the new one's only once it has filled: until then the last step
    // holds each frame at the new ceiling exactly, and from then the gain keeps it below in q31
    // and Q4.27. In q15 the ceiling is 0.1 of full scale rounded down, 3276 of 3276.8, and the
    // gain brings the square to it, not below: the last step holds it there.
    // @relation(CAT-LIMITER-008, scope=function)
    TYPED_TEST(dynamics_fixed_formats, AfterANewDesignTheLastStepHoldsTheNewCeiling) {
        using word                 = raw<TypeParam>;
        constexpr std::size_t look = 16;
        using lim_t                = catenae::limiter<TypeParam, 2, look>;
        const auto a               = catenae::limiter_design<TypeParam>::from_spec({-1.0, 200.0});
        const auto b               = catenae::limiter_design<TypeParam>::from_spec({-20.0, 200.0});
        ASSERT_TRUE(a.has_value() && b.has_value());
        const word        half = to_raw<TypeParam>(0.5); // a square wave at -6 dB: under a, 14 dB over b
        std::vector<word> in(2 * 400);
        for (std::size_t f = 0; f < 400; ++f) {
            in[2 * f]     = f % 2 == 0 ? half : static_cast<word>(-half);
            in[2 * f + 1] = in[2 * f];
        }
        lim_t                 stage(*a);
        typename lim_t::state st{};
        catenae::stage_traits<lim_t>::reset(stage, st);
        catenae::no_workspace ws{};
        std::vector<word>     out(in.size());
        static_cast<void>(
            stage.run(st, ws, catenae::span<const word>(in.data(), 2 * 200), catenae::span<word>(out.data(), 2 * 200)));
        for (std::size_t i = 2 * look; i < 2 * 200; ++i) {
            ASSERT_EQ(out[i], in[i - 2 * look]) << "a cuts nothing, at " << i;
        }
        stage.set_design(*b);
        static_cast<void>(stage.run(st, ws, catenae::span<const word>(in.data() + 2 * 200, 2 * 200),
                                    catenae::span<word>(out.data() + 2 * 200, 2 * 200)));
        const std::int32_t ceiling = b->numbers().ceiling;
        for (std::size_t f = 200; f < 200 + look; ++f) {
            EXPECT_EQ(std::abs(static_cast<std::int32_t>(out[2 * f])), ceiling) << "held at " << f;
            EXPECT_EQ(std::abs(static_cast<std::int32_t>(out[2 * f + 1])), ceiling) << "held at " << f;
        }
        for (std::size_t i = 2 * (200 + look); i < out.size(); ++i) {
            const std::int32_t m = std::abs(static_cast<std::int32_t>(out[i]));
            if constexpr (catenae::format_traits<TypeParam>::fraction_bits == 15) {
                EXPECT_LE(m, ceiling) << "at it, at " << i;
            }
            else {
                EXPECT_LT(m, ceiling) << "within it by the gain, at " << i;
            }
        }
    }

    // ---- All three ----

    // @relation(CAT-COMPRESSOR-001, CAT-EXPANDER-001, CAT-LIMITER-001, scope=function)
    TYPED_TEST(dynamics_fixed_formats, TheyPassTheGenericHarness) {
        const catenae::compressor<TypeParam, 2> c{
            *catenae::compressor_design<TypeParam>::from_spec({-20.0, 4.0, 6.0, 4.0, 40.0, 3.0})};
        const catenae::expander<TypeParam, 2> e{
            *catenae::expander_design<TypeParam>::from_spec({-30.0, 4.0, 6.0, 40.0, 4.0, 20, 40.0})};
        const catenae::limiter<TypeParam, 2, 8> l{*catenae::limiter_design<TypeParam>::from_spec({-6.0, 40.0})};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(c));
        EXPECT_TRUE(catenae_test::counts_are_exact(c));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(c, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(c));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(e));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(e));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(l));
        EXPECT_TRUE(catenae_test::counts_are_exact(l));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(l));
    }

} // namespace
