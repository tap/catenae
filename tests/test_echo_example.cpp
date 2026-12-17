/// @file test_echo_example.cpp
/// @brief The echo example's tables (examples/echo_tables.h): each is what from_spec() makes of the
/// spec beside it.
//
// Copyright 2026 Timothy Place
//
// The tables were printed on the hosted Linux leg (GCC 13, glibc) in hexadecimal; another leg's
// maths library may round a designer's exp, log or pow otherwise, so a real number is held within a
// float ulp of from_spec()'s and a count or a switch exactly.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "echo_tables.h"

namespace {

    /// Whether b is within a float ulp of a.
    bool within_an_ulp(float a, float b) {
        return b >= std::nextafter(a, -std::numeric_limits<float>::infinity())
               && b <= std::nextafter(a, std::numeric_limits<float>::infinity());
    }

    /// A design's numbers as its reals and its counts and switches.
    struct listed {
        std::vector<float>         reals;
        std::vector<std::uint32_t> counts;
    };

    listed list(const catenae::canceller_numbers<float>& n) {
        return {{n.transition, n.noise_smoothing, n.initial_uncertainty, n.uncertainty_decay, n.regularization,
                 n.transient_floor, n.novelty_smoothing, n.novelty_floor, n.narrowband_guard, n.converge_ratio,
                 n.activity_ratio, n.rescue_drop_ratio, n.shadow_transition, n.shadow_ratio},
                {n.narrowband_hold, n.adapt ? 1u : 0u, n.constrained ? 1u : 0u, n.converge_hold, n.rescue_hold,
                 n.rescue_cooldown, n.shadow_hold}};
    }

    listed list(const catenae::canceller_numbers<float, catenae::nlms>& n) {
        return {{n.step_size, n.regularization, n.power_smoothing, n.relative_regularization, n.ipc_smoothing,
                 n.ipc_freeze_threshold, n.transient_freeze_ratio},
                {n.adapt ? 1u : 0u, n.constrained ? 1u : 0u, n.ipc_step_scaling ? 1u : 0u}};
    }

    listed list(const catenae::residual_suppressor_numbers<float>& n) {
        return {{n.suppression_floor, n.over_subtraction, n.leakage_smoothing, n.leakage_gate, n.gain_attack,
                 n.gain_release, n.release_snap, n.low_band_floor, n.floor_smoothing, n.floor_bias, n.guard_loss,
                 n.activity_ratio, n.converge_ratio},
                {n.low_band_bins, n.low_band_certify, n.floor_window, n.comfort_noise ? 1u : 0u, n.seed,
                 n.converge_hold, n.tail_hops}};
    }

    /// The table's numbers against from_spec()'s.
    void expect_table(const listed& table, const listed& made, const char* name) {
        ASSERT_EQ(table.reals.size(), made.reals.size()) << name;
        for (std::size_t i = 0; i < table.reals.size(); ++i) {
            EXPECT_TRUE(within_an_ulp(made.reals[i], table.reals[i]))
                << name << " real " << i << ": " << made.reals[i] << " and the table's " << table.reals[i];
        }
        EXPECT_EQ(table.counts, made.counts) << name;
    }

    // @relation(CAT-CANCELLER-DESIGN-001, CAT-CANCELLER-DESIGN-006, CAT-CANCELLER-DESIGN-007, scope=function)
    TEST(echo_example, TheExampleCancellerTablesAreWhatFromSpecGives) {
        const auto c48 = example::echo_canceller_48k::design_type::from_spec(example::canceller_48k_spec);
        const auto c16 = example::echo_canceller_16k::design_type::from_spec(example::canceller_16k_spec);
        ASSERT_TRUE(c48.has_value() && c16.has_value());
        expect_table(list(example::canceller_48k.numbers()), list(c48->numbers()), "canceller_48k");
        expect_table(list(example::canceller_16k.numbers()), list(c16->numbers()), "canceller_16k");
    }


    // @relation(CAT-CANCELLER-DESIGN-006, CAT-CANCELLER-DESIGN-007, CAT-CANCELLER-DESIGN-008, scope=function)
    TEST(echo_example, TheExampleNlmsTableIsWhatFromSpecGives) {
        const auto n48 = example::echo_nlms_48k::design_type::from_spec(example::nlms_48k_spec);
        ASSERT_TRUE(n48.has_value());
        expect_table(list(example::nlms_48k.numbers()), list(n48->numbers()), "nlms_48k");
    }


    // @relation(CAT-RESIDUAL-SUPPRESSOR-DESIGN-001, CAT-RESIDUAL-SUPPRESSOR-DESIGN-005, scope=function)
    TEST(echo_example, TheExampleSuppressorTablesAreWhatFromSpecGives) {
        const auto s48 = example::echo_suppressor::design_type::from_spec(example::suppressor_48k_spec);
        const auto s16 = example::echo_suppressor::design_type::from_spec(example::suppressor_16k_spec);
        ASSERT_TRUE(s48.has_value() && s16.has_value());
        expect_table(list(example::suppressor_48k.numbers()), list(s48->numbers()), "suppressor_48k");
        expect_table(list(example::suppressor_16k.numbers()), list(s16->numbers()), "suppressor_16k");
    }

} // namespace
