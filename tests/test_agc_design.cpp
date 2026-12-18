/// @file test_agc_design.cpp
/// @brief agc's design (include/catenae/agc_design.h): the numbers of a spec, what is refused, and
/// a table.
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#include <gtest/gtest.h>

#include "catenae/agc_design.h"
#include "catenae/biquad_design.h"
#include "catenae/check.h"
#include "catenae_test/check_trap.h"
#include "leveling_tables.h"

namespace {

    template <typename T>
    class agc_design_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(agc_design_formats, formats, ); // the empty name generator: Clang asks for the third argument

    using catenae::agc_spec;
    using catenae::status;

    constexpr double k_np  = 0.11512925464970228420089957273422; // ln 10 / 20
    const double     k_inf = std::numeric_limits<double>::infinity();
    const double     k_nan = std::numeric_limits<double>::quiet_NaN();

    /// The microphone's spec: an integration of 200 ms, a gate time of 10 ms, an attack of 250 ms
    /// and a release of 3.125 s, at 48 kHz.
    agc_spec microphone() {
        return agc_spec{}
            .with_target_db(-20.0)
            .with_max_gain_db(24.0)
            .with_min_gain_db(-12.0)
            .with_gate_db(-50.0)
            .with_integration_frames(9600.0)
            .with_gate_frames(480.0)
            .with_attack_frames(12000.0)
            .with_release_frames(150000.0);
    }

    /// `x`, as the compiler cannot know it: the C library's `pow` and `expm1`, which the designer
    /// calls, are then called here too, where a constant argument would be folded and rounded
    /// correctly, a C library's result differing from that by an ulp (newlib's, on the Cortex-M).
    double at_run_time(double x) {
        const volatile double held = x;
        return held;
    }

    template <typename T>
    bool same_bits(T a, T b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    // @relation(CAT-AGC-DESIGN-001, scope=function)
    TYPED_TEST(agc_design_formats, TheNumbersAreTheSpecsRoundedOnce) {
        using sample        = TypeParam;
        using design        = catenae::agc_design<sample, 2>;
        const agc_spec spec = microphone().with_reference_db(-0.691);
        const auto     d    = design::from_spec(spec, {1.0, 0.25});
        ASSERT_TRUE(d.has_value());
        const auto& n = d->numbers();
        EXPECT_EQ(n.target, static_cast<sample>((-20.0 + 0.691) * k_np));
        EXPECT_EQ(n.gate, static_cast<sample>(std::pow(10.0, at_run_time((-50.0 + 0.691) / 10.0))));
        EXPECT_EQ(n.max_gain, static_cast<sample>(24.0 * k_np));
        EXPECT_EQ(n.min_gain, static_cast<sample>(-12.0 * k_np));
        EXPECT_EQ(n.mean_step, static_cast<sample>(-std::expm1(at_run_time(-1.0 / 9600.0))));
        EXPECT_EQ(n.gate_step, static_cast<sample>(-std::expm1(at_run_time(-1.0 / 480.0))));
        EXPECT_EQ(n.attack_step, static_cast<sample>(-std::expm1(at_run_time(-1.0 / 12000.0))));
        EXPECT_EQ(n.release_step, static_cast<sample>(-std::expm1(at_run_time(-1.0 / 150000.0))));
        EXPECT_EQ(n.weights[0], sample{1});
        EXPECT_EQ(n.weights[1], sample{0.25});
        // Without weights every channel is weighed 1; a time of 0 is a step of 1.
        const auto ones = design::from_spec(spec.with_attack_frames(0.0));
        ASSERT_TRUE(ones.has_value());
        EXPECT_EQ(ones->numbers().weights[0], sample{1});
        EXPECT_EQ(ones->numbers().weights[1], sample{1});
        EXPECT_EQ(ones->numbers().attack_step, sample{1});
        // A spec of zeros is made: a gate at 0 dB, both limits 0 and every time instant.
        const auto nothing = design::from_spec(agc_spec{0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0});
        ASSERT_TRUE(nothing.has_value());
        EXPECT_EQ(nothing->numbers().gate, sample{1});
        EXPECT_EQ(nothing->numbers().max_gain, sample{0});
        EXPECT_EQ(nothing->numbers().min_gain, sample{0});
        EXPECT_EQ(nothing->numbers().mean_step, sample{1});
    }

    // @relation(CAT-AGC-DESIGN-009, scope=function)
    TYPED_TEST(agc_design_formats, ASpecHasUsableDefaults) {
        using design = catenae::agc_design<TypeParam, 2>;
        constexpr agc_spec d{};
        constexpr auto     same = [](double a, double b) { return !(a < b) && !(a > b); };
        static_assert(same(d.target_db, -20.0) && same(d.max_gain_db, 24.0) && same(d.min_gain_db, -12.0)
                          && same(d.gate_db, -50.0) && same(d.integration_frames, 9600.0) && same(d.gate_frames, 480.0)
                          && same(d.attack_frames, 12000.0) && same(d.release_frames, 150000.0)
                          && same(d.reference_db, 0.0) && std::is_aggregate<agc_spec>::value,
                      "agc_spec: a microphone's leveler at 48 kHz");
        const auto made = design::from_spec(agc_spec{});
        const auto by_place =
            design::from_spec(agc_spec{-20.0, 24.0, -12.0, -50.0, 9600.0, 480.0, 12000.0, 150000.0, 0.0});
        ASSERT_TRUE(made.has_value());
        ASSERT_TRUE(by_place.has_value());
        const auto& n = made->numbers();
        const auto& m = by_place->numbers();
        EXPECT_TRUE(same_bits(n.target, m.target) && same_bits(n.gate, m.gate) && same_bits(n.max_gain, m.max_gain)
                    && same_bits(n.min_gain, m.min_gain) && same_bits(n.mean_step, m.mean_step)
                    && same_bits(n.gate_step, m.gate_step) && same_bits(n.attack_step, m.attack_step)
                    && same_bits(n.release_step, m.release_step) && same_bits(n.weights, m.weights));
        EXPECT_GT(n.max_gain, TypeParam{0}) << "a leveler, whose gain moves";
        // What the defaults are for: a spec that names only what differs.
        const auto programme = design::from_spec(agc_spec{}.with_target_db(-23.0).with_reference_db(-0.691));
        ASSERT_TRUE(programme.has_value());
        EXPECT_TRUE(same_bits(programme->numbers().mean_step, n.mean_step));
    }

    // @relation(CAT-AGC-DESIGN-002, scope=function)
    TYPED_TEST(agc_design_formats, WhatIsNotADesignIsAnInvalidArgument) {
        using design      = catenae::agc_design<TypeParam, 2>;
        const agc_spec ok = microphone();
        ASSERT_TRUE(design::from_spec(ok).has_value());
        const agc_spec bad[] = {
            ok.with_target_db(k_nan),          ok.with_target_db(k_inf),       ok.with_max_gain_db(k_nan),
            ok.with_max_gain_db(k_inf),        ok.with_min_gain_db(-k_inf),    ok.with_gate_db(k_nan),
            ok.with_gate_db(-k_inf),           ok.with_reference_db(k_nan),    ok.with_reference_db(k_inf),
            ok.with_max_gain_db(-0.5),         ok.with_min_gain_db(0.5),       ok.with_integration_frames(-1.0),
            ok.with_integration_frames(k_inf), ok.with_gate_frames(k_nan),     ok.with_attack_frames(-1e-9),
            ok.with_release_frames(k_inf),     ok.with_release_frames(-k_inf),
        };
        for (const agc_spec& spec : bad) {
            const auto d = design::from_spec(spec);
            ASSERT_FALSE(d.has_value());
            EXPECT_EQ(d.error(), status::invalid_argument);
        }
        const std::array<double, 2> weights[] = {{-1.0, 1.0}, {1.0, k_nan}, {k_inf, 1.0}, {0.0, 0.0}, {-0.0, 0.0}};
        for (const auto& w : weights) {
            const auto d = design::from_spec(ok, w);
            ASSERT_FALSE(d.has_value());
            EXPECT_EQ(d.error(), status::invalid_argument);
        }
        // Every invalid argument before any value out of range: a target past 200 dB with a
        // negative weight is the weight's status.
        const auto both = design::from_spec(ok.with_target_db(250.0), {-1.0, 1.0});
        ASSERT_FALSE(both.has_value());
        EXPECT_EQ(both.error(), status::invalid_argument);
    }

    // @relation(CAT-AGC-DESIGN-003, scope=function)
    TYPED_TEST(agc_design_formats, WhatIsOutOfRangeIsOutOfRangeAndEachBoundIsAccepted) {
        using sample         = TypeParam;
        using design         = catenae::agc_design<sample, 2>;
        const agc_spec ok    = microphone();
        const agc_spec far[] = {
            ok.with_target_db(200.5),
            ok.with_target_db(-200.5),
            ok.with_target_db(150.0).with_reference_db(-51.0), // 201 dB less the reference
            ok.with_max_gain_db(200.5),
            ok.with_min_gain_db(-200.5),
            ok.with_gate_db(200.5),
            ok.with_gate_db(-190.5),
            ok.with_gate_db(-100.0).with_reference_db(91.0),    // -191 dB
            ok.with_target_db(-1e308).with_reference_db(1e308), // a difference that is infinite
        };
        for (const agc_spec& spec : far) {
            const auto d = design::from_spec(spec);
            ASSERT_FALSE(d.has_value());
            EXPECT_EQ(d.error(), status::out_of_range);
        }
        const agc_spec bounds[] = {
            ok.with_target_db(200.0),    ok.with_target_db(-200.0), ok.with_max_gain_db(200.0),
            ok.with_min_gain_db(-200.0), ok.with_gate_db(200.0),    ok.with_gate_db(-190.0),
            ok.with_max_gain_db(0.0),    ok.with_min_gain_db(0.0),
        };
        for (const agc_spec& spec : bounds) {
            EXPECT_TRUE(design::from_spec(spec).has_value());
        }
        // What rounding to S breaks: a weight past S's largest, weights that are all 0 in S, a
        // step that is subnormal in S.
        if constexpr (std::is_same<sample, float>::value) {
            const auto inf_weight = design::from_spec(ok, {1e39, 1.0});
            ASSERT_FALSE(inf_weight.has_value());
            EXPECT_EQ(inf_weight.error(), status::out_of_range);
            const auto zero_weights = design::from_spec(ok, {1e-50, 1e-50});
            ASSERT_FALSE(zero_weights.has_value());
            EXPECT_EQ(zero_weights.error(), status::out_of_range);
            const auto slow = design::from_spec(ok.with_release_frames(1e40));
            ASSERT_FALSE(slow.has_value());
            EXPECT_EQ(slow.error(), status::out_of_range);
            EXPECT_TRUE(design::from_spec(ok.with_release_frames(1e37)).has_value());
        }
        else {
            const auto slow = design::from_spec(ok.with_release_frames(1e308));
            ASSERT_FALSE(slow.has_value());
            EXPECT_EQ(slow.error(), status::out_of_range);
            EXPECT_TRUE(design::from_spec(ok.with_release_frames(1e307)).has_value());
        }
        // A spec's invalid argument before its value out of range.
        const auto both = design::from_spec(ok.with_target_db(250.0).with_gate_frames(-1.0));
        ASSERT_FALSE(both.has_value());
        EXPECT_EQ(both.error(), status::invalid_argument);
    }

    // @relation(CAT-AGC-DESIGN-004, scope=function)
    TYPED_TEST(agc_design_formats, ADesignsOwnTableIsTheDesign) {
        using design = catenae::agc_design<TypeParam, 3>;
        const auto d = design::from_spec(microphone(), {1.0, 1.0, 1.41});
        ASSERT_TRUE(d.has_value());
        const design t = design::from_table(d->numbers());
        EXPECT_EQ(std::memcmp(&t, &*d, sizeof(design)), 0);
        EXPECT_TRUE(same_bits(t.numbers().weights[2], d->numbers().weights[2]));
    }

    // @relation(CAT-AGC-DESIGN-005, scope=function)
    TYPED_TEST(agc_design_formats, ATableThatIsNotADesignsIsRejected) {
        using sample    = TypeParam;
        using design    = catenae::agc_design<sample, 2>;
        const auto good = design::from_spec(microphone())->numbers();
        // A constant from a design's own numbers initialises.
        constexpr catenae::agc_numbers<sample, 2> table{sample(-2.3),  sample(1e-5), sample(2.76),
                                                        sample(-1.38), sample(1e-4), sample(2e-3),
                                                        sample(8e-5),  sample(7e-6), {sample{1}, sample{1}}};
        constexpr design                          constant = design::from_table(table);
        static_assert(constant.numbers().gate > sample{0}, "a table that is a design's makes a constant");
        const auto rejects = [](auto n) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design::from_table(n)));
        };
        auto n   = good;
        n.target = std::numeric_limits<sample>::quiet_NaN();
        rejects(n);
        n      = good;
        n.gate = sample{0};
        rejects(n);
        n          = good;
        n.max_gain = sample(-0.1);
        rejects(n);
        n          = good;
        n.min_gain = sample(0.1);
        rejects(n);
        n           = good;
        n.mean_step = sample{2};
        rejects(n);
        n           = good;
        n.gate_step = sample{0};
        rejects(n);
        n             = good;
        n.attack_step = std::numeric_limits<sample>::denorm_min();
        rejects(n);
        n              = good;
        n.release_step = std::numeric_limits<sample>::infinity();
        rejects(n);
        n            = good;
        n.weights[1] = sample(-1);
        rejects(n);
        n         = good;
        n.weights = {sample{0}, sample{0}};
        rejects(n);
        n            = good;
        n.weights[0] = std::numeric_limits<sample>::infinity();
        rejects(n);
    }

    /// Whether b is within a float ulp of a.
    bool within_an_ulp(float a, float b) {
        return b >= std::nextafter(a, -std::numeric_limits<float>::infinity())
               && b <= std::nextafter(a, std::numeric_limits<float>::infinity());
    }

    /// The eight numbers and the weights of a design, in order.
    template <std::size_t Ch>
    std::array<float, 8 + Ch> listed(const catenae::agc_numbers<float, Ch>& n) {
        std::array<float, 8 + Ch> v{n.target,    n.gate,      n.max_gain,    n.min_gain,
                                    n.mean_step, n.gate_step, n.attack_step, n.release_step};
        for (std::size_t c = 0; c < Ch; ++c) {
            v[8 + c] = n.weights[c];
        }
        return v;
    }

    // @relation(CAT-AGC-DESIGN-004, scope=function)
    TEST(agc_design, TheExampleTablesAreWhatMakeGives) {
        // examples/leveling_tables.h, constants: from from_spec() on the hosted Linux leg, bit for bit;
        // within a float ulp of from_spec() wherever another libm rounds the double design otherwise.
        const auto microphone = catenae::agc_design<float, 1>::from_spec(example::microphone_spec);
        const auto programme  = catenae::agc_design<float, 2>::from_spec(example::programme_spec);
        ASSERT_TRUE(microphone.has_value() && programme.has_value());
        const auto mt = listed(example::microphone_design.numbers());
        const auto mm = listed(microphone->numbers());
        for (std::size_t i = 0; i < mt.size(); ++i) {
            EXPECT_TRUE(within_an_ulp(mm[i], mt[i])) << i << ": " << mm[i] << " and the table's " << mt[i];
        }
        const auto pt = listed(example::programme_design.numbers());
        const auto pm = listed(programme->numbers());
        for (std::size_t i = 0; i < pt.size(); ++i) {
            EXPECT_TRUE(within_an_ulp(pm[i], pt[i])) << i << ": " << pm[i] << " and the table's " << pt[i];
        }
        // The high-pass ahead of the microphone's leveler: its row within a float ulp, its numbers
        // as the recursive designs' example tables are checked.
        const auto low_cut = catenae::biquad_design<float, 1>::from_spec(example::low_cut_spec);
        ASSERT_TRUE(low_cut.has_value());
        for (std::size_t j = 0; j < 5; ++j) {
            EXPECT_TRUE(within_an_ulp(low_cut->table()[0][j], example::low_cut.table()[0][j])) << j;
        }
        const auto& rom  = example::low_cut.numbers();
        const auto& made = low_cut->numbers();
        EXPECT_NEAR(static_cast<double>(rom.tail_frames), static_cast<double>(made.tail_frames), 1.0);
        EXPECT_NEAR(static_cast<double>(rom.practical_tail_frames), static_cast<double>(made.practical_tail_frames),
                    1.0);
        EXPECT_EQ(rom.flush_residue, made.flush_residue);
        EXPECT_NEAR(rom.nominal_latency, made.nominal_latency, 1e-5f);
        EXPECT_NEAR(rom.latency_deviation, made.latency_deviation, 1e-3f);
    }

    /// |a - b| at most `tolerance`.
    bool near(std::int64_t a, std::int64_t b, std::int64_t tolerance) {
        return (a > b ? a - b : b - a) <= tolerance;
    }

    // @relation(CAT-AGC-DESIGN-004, CAT-AGC-DESIGN-006, scope=function)
    TEST(agc_design, TheExampleQ427TablesAreWhatMakeGives) {
        // examples/leveling_tables.h, the microphone's designs in Q4.27: from from_spec() on the hosted
        // Linux leg, each word within one of its LSBs where another libm rounds the double design
        // otherwise, the weight and the shift exactly.
        const auto a = catenae::agc_design<catenae::q4_27, 1>::from_spec(example::microphone_spec);
        const auto b = catenae::biquad_design<catenae::q4_27, 1>::from_spec(example::low_cut_spec);
        const auto l = catenae::limiter_design<catenae::q4_27>::from_spec({-1.0, 2400.0});
        ASSERT_TRUE(a.has_value() && b.has_value() && l.has_value());
        const auto& at = example::microphone_design_q4_27.numbers();
        const auto& am = a->numbers();
        EXPECT_TRUE(near(at.target, am.target, 1) && near(at.max_gain, am.max_gain, 1)
                    && near(at.min_gain, am.min_gain, 1));
        EXPECT_TRUE(near(static_cast<std::int64_t>(at.gate), static_cast<std::int64_t>(am.gate), 1));
        EXPECT_TRUE(near(at.mean_coefficient, am.mean_coefficient, 1)
                    && near(at.gate_coefficient, am.gate_coefficient, 1)
                    && near(at.attack_coefficient, am.attack_coefficient, 1)
                    && near(at.release_coefficient, am.release_coefficient, 1));
        EXPECT_EQ(at.weights, am.weights);
        // In q31 the leveler's numbers are the same words.
        const auto q = catenae::agc_design<catenae::q31, 1>::from_spec(example::microphone_spec);
        ASSERT_TRUE(q.has_value());
        EXPECT_TRUE(q->numbers().target == am.target && q->numbers().gate == am.gate
                    && q->numbers().release_coefficient == am.release_coefficient
                    && q->numbers().weights == am.weights);
        for (std::size_t j = 0; j < 5; ++j) {
            EXPECT_TRUE(near(example::low_cut_q4_27.table()[0][j], b->table()[0][j], 1)) << j;
        }
        EXPECT_EQ(example::low_cut_q4_27.gain_shift(), b->gain_shift());
        const auto& rom  = example::low_cut_q4_27.numbers();
        const auto& made = b->numbers();
        EXPECT_NEAR(static_cast<double>(rom.tail_frames), static_cast<double>(made.tail_frames), 1.0);
        EXPECT_NEAR(static_cast<double>(rom.practical_tail_frames), static_cast<double>(made.practical_tail_frames),
                    1.0);
        EXPECT_EQ(rom.flush_residue, made.flush_residue);
        EXPECT_NEAR(rom.nominal_latency, made.nominal_latency, 1e-5f);
        EXPECT_NEAR(rom.latency_deviation, made.latency_deviation, 1e-3f);
        const auto& lt = example::ceiling_design_q4_27.numbers();
        const auto& lm = l->numbers();
        EXPECT_EQ(lt.threshold, lm.threshold);
        EXPECT_TRUE(near(lt.ceiling, lm.ceiling, 1) && near(lt.release, lm.release, 1));
    }

} // namespace
