/// @file test_svf_control.cpp
/// @brief svf with its corner a control's (include/catenae/svf.h, svf_controlled_design.h): the
/// stage contract under a moving control, the clamp, the held form, what a control that does not
/// move gives, and what a moving one can do to the states.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cinttypes>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <tuple>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/svf.h"
#include "catenae/svf_controlled_design.h"
#include "catenae/svf_design.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "lfo_sweep.h"
#include "stated_bound_support.h"
#include "svf_reference.h"

namespace {

    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::svf_control;
    using catenae::svf_response;
    using svf_reference::spec;

    template <typename T>
    class svf_control_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(svf_control_formats, formats, );

    template <typename S>
    constexpr bool is_fixed = catenae::format_traits<S>::is_fixed_point;

    template <typename S>
    using raw_t = catenae::storage_t<S>;

    /// The stage whose corner a control sets.
    template <typename S, std::size_t Ch, std::size_t Sections = 1>
    using controlled = catenae::svf<S, Ch, Sections, svf_control::frequency>;

    template <typename S, std::size_t Sections = 1>
    using design_t = catenae::svf_controlled_design<S, Sections>;

    /// A control's value in S of a corner in cycles per sample: twice it, of Nyquist, in S, or a
    /// q31 word rounded to the nearest in fixed point.
    template <typename S>
    catenae::detail::svf_control_t<S> control_of(double corner) {
        if constexpr (is_fixed<S>) {
            const double word = std::nearbyint(2.0 * corner * 2147483648.0);
            return static_cast<std::int32_t>(std::min(word, 2147483647.0));
        }
        else {
            return static_cast<S>(2.0 * corner);
        }
    }

    /// The design a spec makes over a range, which the test expects to be made.
    template <typename S, std::size_t Sections = 1>
    design_t<S, Sections> ranged(const catenae::svf_spec<S>& s, double lowest, double highest) {
        using real   = typename catenae::svf_control_range<S>::real;
        const auto d = design_t<S, Sections>::from_spec(
            s, catenae::svf_control_range<S>{static_cast<real>(lowest), static_cast<real>(highest)});
        EXPECT_TRUE(d.has_value()) << svf_reference::name_of(s.response) << " at " << static_cast<double>(s.frequency)
                                   << " over " << lowest << " to " << highest;
        if (!d.has_value()) {
            return *design_t<S, Sections>::from_spec(
                spec<S>(svf_response::lowpass, 0.05),
                catenae::svf_control_range<S>{static_cast<real>(0.01), static_cast<real>(0.2)});
        }
        return *d;
    }

    /// A control that moves every frame: about the geometric middle of [lowest, highest], over all
    /// of it, at a rate that is not a divisor of any call.
    template <typename S>
    auto sweep(double lowest, double highest) {
        return [lowest, highest](std::size_t i) {
            const double t = 0.5 + 0.5 * std::sin(0.0137 * static_cast<double>(i));
            return control_of<S>(lowest * std::pow(highest / lowest, t));
        };
    }

    /// A stage with its state, driven a buffer at a time with its control.
    template <typename S, std::size_t Ch, std::size_t Sections>
    struct rig {
        using stage_t   = controlled<S, Ch, Sections>;
        using control_t = catenae::detail::svf_control_t<S>;

        stage_t                 stage;
        typename stage_t::state st{};
        catenae::no_workspace   ws{};

        explicit rig(const design_t<S, Sections>& d)
        : stage(d) {
            stage.reset(st);
        }

        /// The frames of `in` with the control `c`, appended to `out`.
        void run(const std::vector<raw_t<S>>& in, const std::vector<control_t>& c, std::vector<raw_t<S>>& out) {
            std::vector<raw_t<S>> block(in.size());
            const std::size_t     wrote = stage.run(st, ws, catenae::span<const raw_t<S>>(in),
                                                    catenae::span<raw_t<S>>(block), catenae::span<const control_t>(c));
            EXPECT_EQ(wrote, in.size() / Ch);
            out.insert(out.end(), block.begin(), block.end());
        }

        /// One frame of `x` on every channel, with the control `c`; the first channel's output.
        raw_t<S> frame(raw_t<S> x, control_t c) {
            std::vector<raw_t<S>> in(Ch, x);
            std::vector<raw_t<S>> out;
            run(in, std::vector<control_t>{c}, out);
            return out[0];
        }
    };

    /// Noise of `values` values at a level, in S.
    template <typename S>
    std::vector<raw_t<S>> noise(std::size_t values, std::uint32_t seed, double level = 0.5) {
        catenae_test::signal  s(seed);
        std::vector<raw_t<S>> v(values);
        for (raw_t<S>& x : v) {
            const double u = level * s.next<double>();
            if constexpr (is_fixed<S>) {
                x = static_cast<raw_t<S>>(std::nearbyint(
                    u * static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits)));
            }
            else {
                x = static_cast<S>(u);
            }
        }
        return v;
    }

    // --- The stage contract ------------------------------------------------------------------

    // The controlled stage meets the stage contract in every format, at one to four sections, its
    // control moving every frame over its whole range: storage reset from garbage and from zero gives the
    // same output, its counts are exact, its arrival numbers hold, and any split into calls of the frames
    // and of the control with them gives the same bits.
    //
    // @relation(CAT-SVF-031, scope=function)
    TYPED_TEST(svf_control_formats, TheStageMeetsTheStageContractUnderAMovingControl) {
        using sample = TypeParam;
        using one    = controlled<sample, 2, 1>;
        using two    = controlled<sample, 3, 2>;
        using four   = controlled<sample, 1, 4>;
        static_assert(catenae::stage_traits<one>::opted_in && catenae::stage_traits<four>::opted_in, "a stage");
        static_assert(std::is_trivially_copyable<one>::value && std::is_trivially_copyable<typename four::state>::value,
                      "a constant and plain storage");
        static_assert(
            std::is_same<typename one::controls,
                         catenae::control_list<catenae::control_port_for<sample, catenae::unit::frequency>>>::value,
            "a control of a frequency, of Nyquist");
        const one  a(ranged<sample, 1>(spec<sample>(svf_response::lowpass, 0.05, 2.0), 0.01, 0.2));
        const two  b(ranged<sample, 2>(spec<sample>(svf_response::bandpass, 0.02, 1.0, 0.0, 0.0, 0.5), 0.005, 0.3));
        const four c(ranged<sample, 4>(spec<sample>(svf_response::highpass, 0.2, 1.0, 0.0, 0.0, 0.9), 0.1, 0.4));
        const controlled<sample, 2, 3> three(
            ranged<sample, 3>(spec<sample>(svf_response::highpass, 0.02).with_order(5U), 0.005, 0.3));
        const auto by_a = catenae_test::signals(sweep<sample>(0.01, 0.2));
        const auto by_b = catenae_test::signals(sweep<sample>(0.005, 0.3));
        const auto by_c = catenae_test::signals(sweep<sample>(0.1, 0.4));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(a, 1000, by_a));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(b, 1000, by_b));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(c, 1000, by_c));
        EXPECT_TRUE(catenae_test::counts_are_exact(a, 2000, by_a));
        EXPECT_TRUE(catenae_test::counts_are_exact(c, 2000, by_c));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(a, true, 64, by_a));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(b, true, 64, by_b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(a, 1500, by_a));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(b, 1500, by_b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(c, 1500, by_c));
        EXPECT_TRUE(catenae_test::reset_ignores_storage(three, 1000, by_b));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(three, 1500, by_b));
    }

    // A chain gives the stage its control by `control<Stage, unit::frequency>(values)`, and its
    // output is the stage's own.
    //
    // @relation(CAT-SVF-031, scope=function)
    TYPED_TEST(svf_control_formats, AChainGivesTheStageItsControl) {
        using sample  = TypeParam;
        using stage   = controlled<sample, 2, 1>;
        const auto d  = ranged<sample, 1>(spec<sample>(svf_response::lowpass, 0.05, 2.0), 0.01, 0.2);
        const auto in = noise<sample>(2 * 512, 3);
        std::vector<catenae::detail::svf_control_t<sample>> c(512);
        const auto                                          f = sweep<sample>(0.01, 0.2);
        for (std::size_t i = 0; i < c.size(); ++i) {
            c[i] = f(i);
        }
        rig<sample, 2, 1>          alone(d);
        std::vector<raw_t<sample>> want;
        alone.run(in, c, want);
        const auto strip = catenae::chain(stage(d));
        auto       m     = std::make_unique<catenae::memory_of<decltype(strip)>>();
        strip.reset(m->state);
        std::vector<raw_t<sample>> got(in.size());
        EXPECT_EQ(strip.process(*m, catenae::span<const raw_t<sample>>(in), catenae::span<raw_t<sample>>(got),
                                catenae::control<stage, catenae::unit::frequency>(c)),
                  512U);
        EXPECT_TRUE(catenae_test::bit_equal(got, want));
    }

    // --- The held form, the clamp ------------------------------------------------------------

    // run_held is run with the control repeating its last frame's value, and with the design's
    // rest corner before any frame.
    //
    // @relation(CAT-SVF-032, scope=function)
    TYPED_TEST(svf_control_formats, HeldIsRunRepeating) {
        using sample = TypeParam;
        const controlled<sample, 2, 2> stage(
            ranged<sample, 2>(spec<sample>(svf_response::peak, 0.03, 1.0, 0.0, 0.0, 0.7), 0.01, 0.25));
        const auto rest = stage.design().rest();
        EXPECT_TRUE(catenae_test::held_is_run_repeating(stage, catenae_test::signals(sweep<sample>(0.01, 0.25)),
                                                        catenae_test::signals([rest](std::size_t) { return rest; })));
    }

    /// A control's value clamped as the requirement states: one that is not a number, by its
    /// bits, the lowest; below the lowest, the lowest; above the highest, the highest.
    template <typename C>
    C clamp_of(C c, C lowest, C highest) {
        if constexpr (std::is_floating_point<C>::value) {
            if (std::isnan(c)) {
                return lowest;
            }
        }
        return c < lowest ? lowest : (c > highest ? highest : c);
    }

    /// A NaN with a payload and a sign: what a caller's arithmetic can leave in a control.
    template <typename C>
    C nan_of(std::uint32_t payload, bool negative) {
        if constexpr (std::is_same<C, float>::value) {
            std::uint32_t bits = 0x7f800000u | (payload & 0x7fffffu) | (negative ? 0x80000000u : 0u);
            bits               = (bits & 0x7fffffu) == 0 ? bits | 1u : bits;
            float f;
            std::memcpy(&f, &bits, sizeof f);
            return f;
        }
        else {
            std::uint64_t bits =
                0x7ff0000000000000ull | (std::uint64_t{payload} << 20u) | (negative ? 0x8000000000000000ull : 0ull);
            bits = (bits & 0xfffffffffffffull) == 0 ? bits | 1u : bits;
            double d;
            std::memcpy(&d, &bits, sizeof d);
            return d;
        }
    }

    // A control below its range is the lowest, one above it the highest, and one that is not a
    // number, of any sign and payload, the lowest: the output is finite, and is the output of the
    // control clamped so, bit for bit. In fixed point a control is a q31 word, and every word
    // outside the range, the most negative and 0 among them, is clamped the same way.
    //
    // @relation(CAT-SVF-033, scope=function)
    TYPED_TEST(svf_control_formats, AControlOutOfRangeOrNotANumberIsClamped) {
        using sample    = TypeParam;
        using control_t = catenae::detail::svf_control_t<sample>;
        const controlled<sample, 2, 1> stage(
            ranged<sample, 1>(spec<sample>(svf_response::bandpass, 0.05, 4.0), 0.02, 0.15));
        const control_t lowest  = stage.design().lowest();
        const control_t highest = stage.design().highest();
        const auto      inside  = sweep<sample>(0.02, 0.15);
        const auto      wild    = [inside](std::size_t i) -> control_t {
            switch (i % 11) {
            case 0:
                if constexpr (is_fixed<sample>) {
                    return std::numeric_limits<control_t>::min();
                }
                else {
                    return nan_of<control_t>(static_cast<std::uint32_t>(i), i % 2 == 0);
                }
            case 3:
                return control_t{0};
            case 5:
                if constexpr (is_fixed<sample>) {
                    return std::numeric_limits<control_t>::max();
                }
                else {
                    return std::numeric_limits<control_t>::infinity();
                }
            case 7:
                if constexpr (is_fixed<sample>) {
                    return control_t{-5};
                }
                else {
                    return -std::numeric_limits<control_t>::infinity();
                }
            case 9:
                return control_of<sample>(0.4);
            default:
                return inside(i);
            }
        };
        const auto clamp = [lowest, highest](control_t c) { return clamp_of(c, lowest, highest); };
        EXPECT_TRUE(catenae_test::wild_control_is_clamped(stage, catenae_test::signals(wild), std::make_tuple(clamp)));
    }

    /// The output of a stage under the control `c`, a design set before frame `at` of each of
    /// `designs`, in calls of `call` frames; and the same with the control clamped frame by frame
    /// to the ranges `limits` gives, against the stage made with the widest range.
    template <typename S>
    std::vector<raw_t<S>> run_with_designs(const design_t<S>& first, const std::vector<std::size_t>& at,
                                           const std::vector<design_t<S>>&                       designs,
                                           const std::vector<catenae::detail::svf_control_t<S>>& c,
                                           const std::vector<raw_t<S>>& in, std::size_t call) {
        rig<S, 1, 1>          one(first);
        std::vector<raw_t<S>> out;
        std::size_t           next = 0;
        for (std::size_t f = 0; f < in.size();) {
            std::size_t n = std::min(call, in.size() - f);
            if (next < at.size()) {
                if (at[next] == f) {
                    one.stage.set_design(designs[next]);
                    ++next;
                }
                if (next < at.size()) {
                    n = std::min(n, at[next] - f);
                }
            }
            one.run(std::vector<raw_t<S>>(in.begin() + static_cast<std::ptrdiff_t>(f),
                                          in.begin() + static_cast<std::ptrdiff_t>(f + n)),
                    std::vector<catenae::detail::svf_control_t<S>>(c.begin() + static_cast<std::ptrdiff_t>(f),
                                                                   c.begin() + static_cast<std::ptrdiff_t>(f + n)),
                    out);
            f += n;
        }
        return out;
    }

    /// The clamp a stage applies at frame f, from the requirement: before the first design set, the
    /// first's range; from a design set at a frame, the intersection of every range since the last
    /// landing, or the new range's end nearest the old clamp where they do not meet; from the frame
    /// a ramp lands, its design's range.
    template <typename S>
    std::vector<catenae::detail::svf_control_t<S>>
    clamped_by_rule(const design_t<S>& first, const std::vector<std::size_t>& at,
                    const std::vector<design_t<S>>& designs, std::vector<catenae::detail::svf_control_t<S>> c) {
        auto        low     = first.lowest();
        auto        high    = first.highest();
        std::size_t landing = 0;
        std::size_t next    = 0;
        auto        goal    = first;
        for (std::size_t f = 0; f < c.size(); ++f) {
            if (next < at.size() && at[next] == f) {
                const auto& d = designs[next];
                if (d.ramp_frames() == 0) {
                    low  = d.lowest();
                    high = d.highest();
                }
                else if (d.highest() < low) {
                    low = high = d.highest();
                }
                else if (d.lowest() > high) {
                    low = high = d.lowest();
                }
                else {
                    low  = std::max(low, d.lowest());
                    high = std::min(high, d.highest());
                }
                goal    = d;
                landing = f + d.ramp_frames();
                ++next;
            }
            if (f + 1 == landing) {
                low  = goal.lowest();
                high = goal.highest();
            }
            c[f] = clamp_of(c[f], low, high);
        }
        return c;
    }

    // While a ramp runs the clamp is the intersection of every range set since a ramp last landed,
    // and where the new range does not meet the clamp, its end nearest the clamp; the frame a ramp
    // lands, the clamp is its design's range; a design of no ramp takes its range at once. The
    // output under a control sweeping past every range is the output under the control clamped by
    // that rule frame by frame, bit for bit, in any calls.
    //
    // @relation(CAT-SVF-034, scope=function)
    TYPED_TEST(svf_control_formats, TheClampDuringARampIsTheIntersection) {
        using sample    = TypeParam;
        const auto make = [](double lowest, double highest, double rest, std::uint32_t ramp) {
            return ranged<sample, 1>(spec<sample>(svf_response::lowpass, rest, 2.0, 0.0, 0.0, 0.0, ramp), lowest,
                                     highest);
        };
        const auto                                          wide = make(0.001, 0.45, 0.05, 0);
        const std::size_t                                   len  = 3000;
        const auto                                          in   = noise<sample>(len, 7);
        std::vector<catenae::detail::svf_control_t<sample>> c(len);
        const auto                                          f = sweep<sample>(0.0005, 0.48);
        for (std::size_t i = 0; i < len; ++i) {
            c[i] = f(i * 7);
        }
        struct scenario {
            const char*                   name;
            std::vector<std::size_t>      at;
            std::vector<design_t<sample>> designs;
        };
        const std::vector<scenario> scenarios = {
            {"two ranges that meet", {100}, {make(0.05, 0.2, 0.1, 500)}},
            {"three that meet, the third mid-ramp",
             {100, 300, 450},
             {make(0.02, 0.2, 0.1, 400), make(0.05, 0.4, 0.1, 300), make(0.01, 0.1, 0.05, 200)}},
            {"a range above the clamp", {200}, {make(0.2, 0.4, 0.3, 700)}},
            {"a range below it, mid-ramp", {200, 400}, {make(0.1, 0.3, 0.2, 500), make(0.002, 0.01, 0.005, 600)}},
            {"a jump, then a ramp", {100, 150}, {make(0.1, 0.3, 0.2, 0), make(0.01, 0.15, 0.05, 300)}},
        };
        for (const scenario& s : scenarios) {
            const auto rule  = clamped_by_rule<sample>(wide, s.at, s.designs, c);
            const auto want  = run_with_designs<sample>(wide, s.at, s.designs, rule, in, len);
            const auto whole = run_with_designs<sample>(wide, s.at, s.designs, c, in, len);
            const auto bits  = run_with_designs<sample>(wide, s.at, s.designs, c, in, 37);
            EXPECT_TRUE(catenae_test::bit_equal(whole, want)) << s.name;
            EXPECT_TRUE(catenae_test::bit_equal(bits, want)) << s.name << ", in calls of 37 frames";
        }
    }

    // Every channel under one control is the one-channel stage's bits under that control.
    //
    // @relation(CAT-SVF-035, scope=function)
    TYPED_TEST(svf_control_formats, EveryChannelIsTheOneChannelStage) {
        using sample            = TypeParam;
        constexpr std::size_t n = 700;
        const auto d3 = ranged<sample, 2>(spec<sample>(svf_response::notch, 0.04, 2.0, 0.0, 0.0, 0.6), 0.005, 0.3);
        const auto in = noise<sample>(3 * n, 9);
        std::vector<catenae::detail::svf_control_t<sample>> c(n);
        const auto                                          f = sweep<sample>(0.005, 0.3);
        for (std::size_t i = 0; i < n; ++i) {
            c[i] = f(3 * i);
        }
        rig<sample, 3, 2>          three(d3);
        std::vector<raw_t<sample>> all;
        three.run(in, c, all);
        for (std::size_t ch = 0; ch < 3; ++ch) {
            std::vector<raw_t<sample>> mine(n);
            for (std::size_t i = 0; i < n; ++i) {
                mine[i] = in[3 * i + ch];
            }
            rig<sample, 1, 2>          one(d3);
            std::vector<raw_t<sample>> out;
            one.run(mine, c, out);
            for (std::size_t i = 0; i < n; ++i) {
                ASSERT_TRUE(std::memcmp(&out[i], &all[3 * i + ch], sizeof out[i]) == 0)
                    << "channel " << ch << ", frame " << i;
            }
        }
    }

    // --- The reciprocal ----------------------------------------------------------------------

    /// Whether a1 is above 2^82 / d: a1 d against 2^82 in two halves.
    inline bool above_quotient(std::uint32_t a1, std::uint64_t d) {
        const std::uint64_t     lo  = (d & 0xffffffffu) * a1;
        const std::uint64_t     hi  = (d >> 32u) * a1 + (lo >> 32u);
        constexpr std::uint64_t top = std::uint64_t{1} << 50u;
        return hi > top || (hi == top && (lo & 0xffffffffu) != 0);
    }

    /// How far a1 is below 2^82 / d, in its last bit.
    inline double below_quotient(std::uint32_t a1, std::uint64_t d) {
        const double gap = 4835703278458516698824704.0 / static_cast<double>(d) - static_cast<double>(a1);
        return above_quotient(a1, d) ? std::min(gap, -0.0) : std::max(gap, 0.0);
    }

    /// The bound the requirement states, in the last bit of Q1.30.
    constexpr double control_reciprocal_bound = 1.25;

    /// What the frames' reciprocals did: how each was taken, and the worst against its quotient.
    struct reciprocal_tally {
        double      worst = 0.0;
        std::size_t above = 0, kept = 0, stepped = 0, divided = 0, total = 0, unchanged = 0;

        /// One frame, its divisor `before` and `d` and its `a1` before and after.
        void add(std::uint64_t before, std::uint32_t seed, std::uint64_t d, std::uint32_t a1) {
            const std::uint64_t moved = d > before ? d - before : before - d;
            if (moved == 0u) {
                ++kept;
                unchanged += a1 == seed ? 1 : 0;
            }
            else if (moved <= (before >> 8u)) {
                ++stepped;
            }
            else {
                ++divided;
            }
            const double b = below_quotient(a1, d);
            above += b < 0.0 ? 1 : 0;
            worst = std::max(worst, b);
            ++total;
        }
    };

    /// The worst of every frame's `a1` against the quotient of its divisor, under a control that
    /// moves slowly, fast, or not at all, over designs at random.
    template <typename S>
    void reciprocal_under_a_control() {
        catenae_test::signal noise_of(0x1b873593u);
#if defined(CATENAE_TEST_EMULATED)
        const int         designs = 12;
        const std::size_t frames  = 1500;
#else
        const int         designs = 120;
        const std::size_t frames  = 6000;
#endif
        reciprocal_tally t;
        for (int i = 0; i < designs; ++i) {
            const double u    = 0.5 * (noise_of.next<double>() + 1.0);
            const double low  = 1e-3 * std::pow(40.0, u);
            const double high = std::min(low * std::pow(2.0, 1.0 + 4.0 * u), 0.45);
            const double q    = std::pow(10.0, 0.5 * noise_of.next<double>());
            const auto   r    = svf_reference::every_response[static_cast<std::size_t>(i) % 7];
            const auto   made = design_t<S>::from_spec(
                spec<S>(r, std::sqrt(low * high), q, 6.0),
                catenae::svf_control_range<S>{static_cast<float>(low), static_cast<float>(high)});
            if (!made) {
                continue;
            }
            rig<S, 1, 1> one(*made);
            const double rate = i % 3 == 0 ? 0.0 : (i % 3 == 1 ? 2e-4 : 0.05);
            for (std::size_t f = 0; f < frames; ++f) {
                const double        at     = 0.5 + 0.5 * std::sin(rate * static_cast<double>(f));
                const auto          c      = control_of<S>(low * std::pow(high / low, rate > 0.0 ? at : 0.5));
                const std::uint64_t before = one.st.divisor[0];
                const auto          seed   = static_cast<std::uint32_t>(one.st.derived[0][0]);
                one.frame(0, c);
                t.add(before, seed, one.st.divisor[0], static_cast<std::uint32_t>(one.st.derived[0][0]));
            }
        }
        std::printf("%s: the reciprocal over %zu frames under a control: at most %.6f of a bit below the quotient, "
                    "above it %zu times; %zu frames kept the frame before's, %zu took the two steps, %zu the "
                    "quotient\n",
                    std::is_same<S, q15>::value ? "q15" : (std::is_same<S, q31>::value ? "q31" : "Q4.27"), t.total,
                    t.worst, t.above, t.kept, t.stepped, t.divided);
        EXPECT_EQ(t.above, 0U);
        EXPECT_EQ(t.unchanged, t.kept) << "a frame whose divisor did not move changed its a1";
        EXPECT_LE(t.worst, control_reciprocal_bound);
        EXPECT_GT(t.kept, 0U);
        EXPECT_GT(t.stepped, 0U);
        EXPECT_GT(t.divided, 0U);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's figures, the same in each format: 1.219 at worst, to its last digit,
        // over 720,000 frames, 240,069 of which kept the frame before's, 397,762 took the two
        // steps and 82,169 the quotient.
        EXPECT_NEAR(t.worst, 1.219, 0.0005);
        EXPECT_EQ(t.total, 720000U);
        EXPECT_EQ(t.kept, 240069U);
        EXPECT_EQ(t.stepped, 397762U);
        EXPECT_EQ(t.divided, 82169U);
#endif
    }

    // In fixed point a frame's `a1` is the frame before's where its divisor did not move, two
    // Newton steps from it where it moved by at most 1/256, and otherwise the quotient and a step:
    // never above 2^82 / d and at most 1.25 of Q1.30's last bit below it, under a control at rest,
    // slow or fast, over designs at random. It prints the worst.
    //
    // @relation(CAT-SVF-036, scope=function)
    TEST(svf_control, TheReciprocalUnderAControlIsWithinItsBound) {
        reciprocal_under_a_control<q31>();
        reciprocal_under_a_control<q15>();
        reciprocal_under_a_control<q4_27>();
    }

    // --- A control that does not move --------------------------------------------------------

    /// The row's `g` the controlled stage runs at a control, in double.
    template <typename S>
    double controlled_g(catenae::detail::svf_control_t<S> c, catenae::detail::svf_factor_t<S> factor) {
        if constexpr (is_fixed<S>) {
            return catenae::detail::svf_times_factor(catenae::detail::svf_fit_g_q26(c), factor) / 67108864.0;
        }
        else {
            return static_cast<double>(catenae::svf_fit_g(c) * factor);
        }
    }

    /// A design's own `g`, in double.
    template <typename S>
    double designed_g(const catenae::svf_design<S, 1>& d) {
        if constexpr (is_fixed<S>) {
            return d.rows()[0][0] / 67108864.0;
        }
        else {
            return static_cast<double>(d.rows()[0][0]);
        }
    }

    /// A raw sample of a value in units of 1.
    template <typename S>
    raw_t<S> sample_of(double v) {
        if constexpr (is_fixed<S>) {
            return static_cast<raw_t<S>>(
                std::nearbyint(v * static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits)));
        }
        else {
            return static_cast<S>(v);
        }
    }

    template <typename S>
    double value_of(raw_t<S> x) {
        if constexpr (is_fixed<S>) {
            return static_cast<double>(x)
                   / static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);
        }
        else {
            return static_cast<double>(x);
        }
    }

    /// What a corner's error of δ, relative, does at most at a resonance of Q to an input of peak 1:
    /// 2 Q^2 δ for a response whose gain at its corner is Q, 4 Q δ for an all-pass, 2 Q δ for a
    /// notch; the larger of the three, which is the first wherever Q is at least 2.
    inline double slope_bound(double q) {
        return std::max({2.0 * q * q, 4.0 * q, 2.0 * q, 2.0});
    }

    /// `n` of S's last bit, in units of 1: 0 in float and double.
    template <typename S>
    double last_bits(double n) {
        if constexpr (is_fixed<S>) {
            return n / static_cast<double>(std::int64_t{1} << catenae::format_traits<S>::fraction_bits);
        }
        else {
            return 0.0 * n;
        }
    }

    /// The relative error the arithmetic itself leaves in a frame, whatever the words: in fixed
    /// point the last bit of `a1`, a Q1.30 word, as a part of it, which is coarse near Nyquist
    /// where `a1` is small; in float four of its ulps, in double four of double's.
    template <typename S, typename Rig>
    double arithmetic_of(const Rig& a) {
        if constexpr (is_fixed<S>) {
            return 1.0 / static_cast<double>(a.st.derived[0][0]);
        }
        else {
            return 4.0 * static_cast<double>(std::numeric_limits<S>::epsilon()) / 2.0;
        }
    }

    /// The largest difference between the controlled stage held at its rest corner and the stage
    /// designed at that corner, on a sine at the corner of peak 0.9 / Q (0.9 under Q 1) over twelve
    /// time constants, against the bound the requirement states; or -1 where the two words are one.
    template <typename S>
    double steady_against_design(svf_response r, double corner, double q, double& bound_used) {
        const auto inner = catenae::svf_design<S, 1>::from_spec(spec<S>(r, corner, q));
        if (!inner) {
            return -2.0; // from_spec() refuses it, as the requirement's table says
        }
        const auto            d      = ranged<S, 1>(spec<S>(r, corner, q), 0.0, 0.0);
        const double          g_c    = controlled_g<S>(d.rest(), d.factor());
        const double          g_d    = designed_g<S>(*inner);
        const double          delta  = std::fabs(g_c - g_d) / g_d;
        const double          peak   = 0.9 / std::max(q, 1.0);
        const auto            tau    = static_cast<std::size_t>(std::max(q, 0.5) / (svf_reference::pi * corner));
        const std::size_t     frames = std::min<std::size_t>(12 * tau + 1000, 8000000);
        rig<S, 1, 1>          a(d);
        catenae::svf<S, 1, 1> b(*inner);
        typename catenae::svf<S, 1, 1>::state bs{};
        catenae::no_workspace                 ws{};
        b.reset(bs);
        double                  worst = 0.0;
        std::array<raw_t<S>, 1> x{};
        std::array<raw_t<S>, 1> yb{};
        const auto              rest = d.rest();
        for (std::size_t n = 0; n < frames; ++n) {
            x[0] = sample_of<S>(peak * std::sin(2.0 * svf_reference::pi * corner * static_cast<double>(n)));
            const raw_t<S> ya = a.frame(x[0], rest);
            b.run(bs, ws, catenae::span<const raw_t<S>>(x), catenae::span<raw_t<S>>(yb));
            worst = std::max(worst, std::fabs(value_of<S>(ya) - value_of<S>(yb[0])));
        }
        bound_used =
            1.5 * peak * slope_bound(q) * delta + 2.0 * peak * slope_bound(q) * arithmetic_of<S>(a) + last_bits<S>(3.0);
        if (!(delta > 0.0)) {
            bound_used = -1.0;
            return worst; // the same word: the same filter, which the caller requires bit for bit
        }
        return worst;
    }

    /// A table's corner for the held control, and whether the fit's word there is the designer's.
    struct held_corner {
        double corner;
        bool   same; // the table's: the two words are one
    };

    /// The four responses the held control is measured over.
    constexpr std::array<svf_response, 4> held_responses = {svf_response::lowpass, svf_response::bandpass,
                                                            svf_response::allpass, svf_response::notch};

    /// q31's rows: bit for bit where the words are one, within the bound where they are not.
    void held_in_q31(const std::vector<held_corner>& rows, const std::vector<double>& qs) {
        for (const held_corner& at : rows) {
            for (const double q : qs) {
                for (const svf_response r : held_responses) {
                    double       bound = 0.0;
                    const double worst = steady_against_design<q31>(r, at.corner, q, bound);
                    if (worst < -1.5) {
                        continue;
                    }
                    if (at.same) {
                        EXPECT_LT(bound, 0.0) << "q31 at " << at.corner << ": the two words differ";
                        EXPECT_EQ(worst, 0.0)
                            << "q31 " << svf_reference::name_of(r) << " at " << at.corner << ", Q " << q;
                        continue;
                    }
                    const double apart = worst / (0.9 / std::max(q, 1.0));
                    std::printf("q31 %-9s at %.9g, Q %g: %.3g of the input's peak apart, the bound %.3g\n",
                                svf_reference::name_of(r), at.corner, q, apart, bound / (0.9 / std::max(q, 1.0)));
                    EXPECT_LE(worst, bound) << "q31 " << svf_reference::name_of(r) << " at " << at.corner;
                    // The requirement's worst, to its last digit: at 1.00002973e-4 of the rate and
                    // Q 100 a low-pass's outputs 0.948 of the input's peak apart, a notch's 0.0095.
                    if (std::fabs(at.corner - 0.000100002973) < 1e-15 && q > 99.0) {
                        if (r == svf_response::lowpass) {
                            EXPECT_NEAR(apart, 0.948, 0.0005);
                        }
                        else if (r == svf_response::notch) {
                            EXPECT_NEAR(apart, 0.0095, 0.00005);
                        }
                    }
                }
            }
        }
    }

    /// q15's low-pass at two corners whose words differ, within the bound.
    void held_in_q15() {
        for (const double corner : {0.000100002973, 0.100000024}) {
            for (const double q : {10.0, 30.0}) {
                double       bound = 0.0;
                const double worst = steady_against_design<q15>(svf_response::lowpass, corner, q, bound);
                if (worst > -1.5) {
                    std::printf("q15 low-pass at %.9g, Q %g: %.3g of the input's peak apart, the bound %.3g\n", corner,
                                q, worst / (0.9 / q), bound / (0.9 / q));
                    EXPECT_LE(worst, bound < 0.0 ? 0.0 : bound) << "q15 at " << corner << ", Q " << q;
                }
            }
        }
    }

    /// float's corners from 1e-4 of the rate to just below Nyquist.
    void held_in_float() {
        // A row runs twelve time constants, 3.8 million frames at 1e-4 of the rate and Q 100: under an
        // emulator the lowest corner is 1e-3, a tenth of them.
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> corners = {0.001, 0.1, 0.4998};
        const std::vector<double> qs      = {0.7071, 10.0, 100.0};
#else
        const std::vector<double> corners = {0.0001, 0.01, 0.1, 0.4, 0.4998};
        const std::vector<double> qs      = {0.7071, 10.0, 100.0};
#endif
        for (const double corner : corners) {
            for (const double q : qs) {
                for (const svf_response r : held_responses) {
                    double       bound = 0.0;
                    const double worst = steady_against_design<float>(r, corner, q, bound);
                    if (worst < -1.5) {
                        continue;
                    }
                    if (bound < 0.0) {
                        EXPECT_EQ(worst, 0.0) << "float " << svf_reference::name_of(r) << " at " << corner;
                    }
                    else {
                        EXPECT_LE(worst, bound)
                            << "float " << svf_reference::name_of(r) << " at " << corner << ", Q " << q;
                    }
                }
            }
        }
    }

    // A control held at a design's own corner gives the filter of the fit's `g` there and not the
    // designer's: where the two give one word the output is the designed stage's, bit for bit, and
    // where they do not the two outputs differ by at most the input's peak times the design's own
    // slope at its corner (2 Q^2, 4 Q or 2 Q, the largest) times the corner's error with a margin of
    // a half, and times twice the error the arithmetic leaves whatever the words (in fixed point the
    // last bit of `a1` as a part of it, coarse near Nyquist; in float and double four ulps), with
    // three of the sample's last bit in fixed point: a low-pass, a band-pass, an all-pass and a
    // notch at Q 0.7071 to 100 and the table's corners from 1e-4 of the rate. It prints each.
    //
    // @relation(CAT-SVF-037, scope=function)
    TEST(svf_control, AControlThatDoesNotMoveIsTheDesignWithinTheCornersErrorInQ31) {
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<held_corner> rows = {{0.01, true}, {0.0100000072, false}, {0.100000024, false}};
        const std::vector<double>      qs   = {0.7071, 10.0};
#else
        const std::vector<held_corner> rows = {{0.0001, true},          {0.01, true},           {0.1, true},
                                               {0.000100002973, false}, {0.00100000517, false}, {0.0100000072, false},
                                               {0.100000024, false},    {0.400000006, false},   {0.488999993, false}};
        const std::vector<double>      qs   = {0.7071, 10.0, 100.0};
#endif
        held_in_q31(rows, qs);
    }


    // The same in q15, its low-pass at two corners whose words differ.
    //
    // @relation(CAT-SVF-037, scope=function)
    TEST(svf_control, AControlThatDoesNotMoveIsTheDesignWithinTheCornersErrorInQ15) {
        held_in_q15();
    }


    // The same in float, from 1e-4 of the rate to just below Nyquist.
    //
    // @relation(CAT-SVF-037, scope=function)
    TEST(svf_control, AControlThatDoesNotMoveIsTheDesignWithinTheCornersErrorInFloat) {
        held_in_float();
    }


    // --- The damping under a control -------------------------------------------------------

    // Under a control `g` takes values no design holds. For every float control from the least a
    // range may hold to the greatest, a k of 0.01 (Q 100), and every 64th float at k of 0.02,
    // 0.1, 1.4142 and 2, the damping of the words a frame holds, `1 - a1 - g a2` computed exactly,
    // is above 0, the kernel's own test refuses none, and it stands within the bounds it prints
    // of `k a2`.
    //
    // @relation(CAT-SVF-040, scope=function)
    TEST(svf_control, TheDampingOfAFramesWordsUnderAControl) {
#if defined(CATENAE_TEST_EMULATED)
        const std::uint32_t every = 65536, others = 1048576;
#else
        const std::uint32_t every = 1, others = 64;
#endif
        const float   least = 2.0f * catenae::svf_min_frequency<float>;
        const float   most  = 2.0f * catenae::svf_max_frequency<float>;
        std::uint32_t first = 0, last = 0;
        std::memcpy(&first, &least, sizeof first);
        std::memcpy(&last, &most, sizeof last);
        for (const float k : {0.01f, 0.02f, 0.1f, 1.4142f, 2.0f}) {
            const std::uint32_t stride = k < 0.015f ? every : others;
            double              low = 0.0, high = 0.0;
            std::size_t         count = 0, refused = 0, undamped = 0;
            for (std::uint32_t bits = first; bits <= last; bits += stride) {
                float c;
                std::memcpy(&c, &bits, sizeof c);
                const float  g    = catenae::svf_fit_g(c);
                const auto   d    = catenae::detail::svf_derived(g, k);
                const float  half = svf_reference::half_damping(g, d[0], d[1]);
                const double off  = static_cast<double>(half) / static_cast<double>(k * d[1]) - 1.0;
                low               = std::min(low, off);
                high              = std::max(high, off);
                undamped += half > 0.0f ? 0U : 1U;
                refused += catenae::detail::svf_damped(g, k, d[0], d[1]) ? 0U : 1U;
                ++count;
                if (last - bits < stride) {
                    break;
                }
            }
            std::printf("float, k %g: over %zu controls from %g to %g of Nyquist the damping of the words stands "
                        "from %+.3f %% to %+.3f %% of k a2; the kernel's test refuses %zu\n",
                        static_cast<double>(k), count, static_cast<double>(least), static_cast<double>(most),
                        100.0 * low, 100.0 * high, refused);
            EXPECT_EQ(undamped, 0U) << "k " << k;
            EXPECT_EQ(refused, 0U) << "k " << k;
            EXPECT_LE(std::max(-low, high), 0.125) << "k " << k;
#if !defined(CATENAE_TEST_EMULATED)
            // The requirement's figures, in % of k a2, each to its last digit: from -3.231 to
            // +3.743 at a k of 0.01, within 1.252 at 0.02, 0.344 at 0.1 and 0.023 at 1.4142.
            const double within = 100.0 * std::max(-low, high);
            if (k < 0.015f) {
                EXPECT_NEAR(100.0 * low, -3.231, 0.0005);
                EXPECT_NEAR(100.0 * high, 3.743, 0.0005);
            }
            else if (k < 0.05f) {
                EXPECT_NEAR(within, 1.252, 0.0005);
            }
            else if (k < 0.5f) {
                EXPECT_NEAR(within, 0.344, 0.0005);
            }
            else if (k < 1.5f) {
                EXPECT_NEAR(within, 0.023, 0.0005);
            }
#endif
        }
    }


    // --- A moving control and the states -----------------------------------------------------

    /// S's full scale in a state, and a state's limit in full scales.
    template <typename S>
    constexpr double full_scale = static_cast<double>(
        std::uint64_t{1} << (8u * sizeof(catenae::detail::svf_state_t<S>) - 1u
                             - static_cast<unsigned>(
                                 catenae::detail::k_svf_headroom<catenae::detail::svf_state_t<S>>)));

    template <typename S>
    constexpr double limit_scales =
        static_cast<double>(catenae::detail::k_svf_state_limit<catenae::detail::svf_state_t<S>>) / full_scale<S>;

    /// The largest of a one-section stage's states, in full scales.
    template <typename S>
    double largest_state(const rig<S, 1, 1>& one) {
        double m = 0.0;
        for (const auto v : one.st.ic[0][0]) {
            m = std::max(m, std::fabs(static_cast<double>(v)) / full_scale<S>);
        }
        return m;
    }

    /// The frames in which a section of `g` and `k` decays from S's states' limit to below their
    /// last bit, a quarter more, from the radius of its poles.
    template <typename S>
    std::size_t frames_to_rest(double g, double k) {
        const double r2    = (1.0 - g * k + g * g) / (1.0 + g * k + g * g);
        const double decay = -0.5 * std::log(r2);
        return static_cast<std::size_t>(1.25 * std::log(limit_scales<S> * full_scale<S>) / decay) + 1000;
    }

    /// The largest steady sum of either state of a low-pass of the given Q at the corners of the
    /// top two octaves below 0.249 of the rate, where they rise toward it: the largest the count
    /// can have seen.
    double largest_steady_sum(double q) {
#if defined(CATENAE_TEST_EMULATED)
        const int corners = 12;
#else
        const int corners = 120;
#endif
        double steady = 0.0;
        for (int i = 0; i <= corners; ++i) {
            const double corner = 0.249 * std::pow(0.25, static_cast<double>(i) / corners);
            const double g      = std::tan(svf_reference::pi * corner);
            const double k      = 1.0 / q;
            const double a1     = 1.0 / (1.0 + g * (g + k));
            const double a2     = g * a1;
            double       v1 = 0.0, v2 = 0.0, s1 = 0.0, s2 = 0.0, ic1 = 0.0, ic2 = 0.0;
            for (int n = 0; n < 40000; ++n) {
                const double v0 = n == 0 ? 1.0 : 0.0;
                const double v3 = v0 - ic2;
                v1              = a1 * ic1 + a2 * v3;
                v2              = ic2 + g * v1;
                ic1             = 2.0 * v1 - ic1;
                ic2             = 2.0 * v2 - ic2;
                s1 += std::fabs(ic1);
                s2 += std::fabs(ic2);
            }
            steady = std::max({steady, s1, s2});
        }
        return steady;
    }

    /// Where the witness took a q31 filter's states: the largest, the frames at the limit, and
    /// whether one passed it.
    struct witness_reach {
        double      top    = 0.0;
        std::size_t at_top = 0;
        bool        wrong  = false;
    };

    /// The hardest control the search found, 60,000 frames of it, through `one`.
    template <typename Design>
    witness_reach drive_witness(const Design& d, rig<q31, 1, 1>& one) {
        witness_reach w;
        for (std::size_t n = 0; n < 60000; ++n) {
            const std::size_t p    = n % 44;
            const bool        high = p == 0 || p == 21 || p == 22 || p == 43;
            const raw_t<q31>  x =
                p < 22 ? std::numeric_limits<raw_t<q31>>::min() : std::numeric_limits<raw_t<q31>>::max();
            static_cast<void>(one.frame(x, high ? d.highest() : d.lowest()));
            const double s = largest_state(one);
            w.top          = std::max(w.top, s);
            w.at_top += s >= limit_scales<q31> ? 1 : 0;
            w.wrong = w.wrong || s > limit_scales<q31>;
        }
        return w;
    }

    // Under a moving control a state can pass the largest sum from_spec() counted over its range, and
    // reach its limit, where the kernel saturates. The witness is the hardest control the design's
    // search found over 0.0002 to 0.498 of Nyquist at Q 100, which repeats every 44 frames: a frame
    // at the upper end, twenty at the lower, and a frame at the upper end again, the input at full
    // scale of one sign, then the same of the other. In q31 a low-pass of Q 93 over that range,
    // which from_spec() accepts, is driven by it: its states stop at 180 full scales and never wrap, and
    // with the control then held and zero input the output returns to 0 and stays there. At Q 90
    // and Q 85 the same control passes the largest steady sum by a tenth, under the limit. It
    // prints each.
    //
    // @relation(CAT-SVF-038, scope=function)
    TEST(svf_control, AMovingControlCanTakeAStateToItsLimitAndItComesBack) {
#if defined(CATENAE_TEST_EMULATED)
        const std::vector<double> qs = {93.0, 85.0};
#else
        const std::vector<double> qs = {93.0, 90.0, 85.0};
#endif
        for (const double q : qs) {
            const auto          d = ranged<q31, 1>(spec<q31>(svf_response::lowpass, 0.1, q), 0.0001, 0.249);
            rig<q31, 1, 1>      one(d);
            const witness_reach w      = drive_witness(d, one);
            const double        steady = largest_steady_sum(q);
            std::printf("q31 low-pass, Q %g, over 1e-4 to 0.249 of the rate: the hardest control takes a state to "
                        "%.4f full scales (%zu frames at the limit) where the largest steady sum is %.2f\n",
                        q, w.top, w.at_top, steady);
            EXPECT_FALSE(w.wrong) << "a state passed its limit";
            if (q > 92.0) {
                EXPECT_GT(w.at_top, 0U) << "the witness no longer reaches the limit";
                // The requirement's limit of 180 full scales, reached exactly.
                EXPECT_EQ(limit_scales<q31>, 180.0);
                EXPECT_EQ(w.top, limit_scales<q31>);
            }
            else {
                EXPECT_GT(w.top, 1.05 * steady) << "the witness no longer passes the steady sum";
            }
#if !defined(CATENAE_TEST_EMULATED)
            // The requirement's figures, each to its last digit: at Q 93 the largest steady sum
            // 167.90, at Q 90 and 85 the steady sum passed by 10.1 % and 10.0 %.
            if (q > 92.0) {
                EXPECT_NEAR(steady, 167.90, 0.005);
            }
            else {
                EXPECT_NEAR(100.0 * (w.top / steady - 1.0), q > 87.0 ? 10.1 : 10.0, 0.05) << "Q " << q;
            }
#endif
            const raw_t<q31>  high = d.highest();
            const double      g    = controlled_g<q31>(high, d.factor());
            const std::size_t rest = frames_to_rest<q31>(g, 1.0 / q);
            std::size_t       last = 0;
            for (std::size_t n = 0; n < rest + 10000; ++n) {
                if (one.frame(0, high) != 0) {
                    last = n;
                }
            }
            EXPECT_LT(last, rest) << "Q " << q << ": the output has not come back to 0";
        }
    }

    // A ramp between two designs whose ranges do not meet steps `g` at its first frame, to the new
    // range's end nearest the old, and its words between the two designs are no design's: over a
    // ramp of 1,048,576 frames in q31 from a low-pass of Q 60 over 0.01 to 0.1 of the rate to one of
    // Q 2 over 0.45 to 0.49, under a full-scale square at 0.45 of the rate and a control at the old
    // range's middle, the clamp holds the control at 0.45 while `k` climbs from 1/60, where a
    // steady sum is 490 full scales, and the states reach
    // their limit, saturate there and never pass it; the ramp lands with the new range's clamp,
    // and then, the control held and zero input, the output returns to 0 and stays there. It
    // prints the frames at the limit.
    //
    // @relation(CAT-SVF-039, scope=function)
    TEST(svf_control, ARampBetweenRangesThatDoNotMeetSaturatesAndComesBack) {
#if defined(CATENAE_TEST_EMULATED)
        const std::uint32_t ramp = 65536;
#else
        const std::uint32_t ramp = 1048576;
#endif
        const auto from = ranged<q31, 1>(spec<q31>(svf_response::lowpass, 0.03, 60.0), 0.01, 0.1);
        const auto to   = ranged<q31, 1>(spec<q31>(svf_response::lowpass, 0.47, 2.0, 0.0, 0.0, 0.0, ramp), 0.45, 0.49);
        rig<q31, 1, 1> one(from);
        const auto     c = control_of<q31>(0.03);
        one.frame(0, c);
        one.stage.set_design(to);
        double      top    = 0.0;
        std::size_t at_top = 0;
        bool        wrong  = false;
        for (std::uint32_t n = 0; n < ramp; ++n) {
            const raw_t<q31> x = std::cos(2.0 * svf_reference::pi * 0.45 * static_cast<double>(n)) >= 0.0
                                     ? std::numeric_limits<raw_t<q31>>::max()
                                     : std::numeric_limits<raw_t<q31>>::min();
            one.frame(x, c);
            const double s = largest_state(one);
            top            = std::max(top, s);
            at_top += s >= limit_scales<q31> ? 1 : 0;
            wrong = wrong || s > limit_scales<q31>;
            if (n == 0) {
                EXPECT_EQ(one.st.low, to.lowest()) << "the clamp is not the new range's end nearest the old";
                EXPECT_EQ(one.st.high, to.lowest());
            }
        }
        EXPECT_EQ(one.st.remaining, 0U);
        EXPECT_EQ(one.st.low, to.lowest()) << "the ramp landed with another clamp";
        std::printf("q31: a ramp of %" PRIu32
                    " frames between ranges that do not meet takes a state to %.4f full scales, "
                    "%zu frames at the limit\n",
                    ramp, top, at_top);
        EXPECT_FALSE(wrong) << "a state passed its limit";
        EXPECT_GT(at_top, 0U) << "the ramp no longer reaches the limit";
        EXPECT_EQ(top, limit_scales<q31>) << "the states did not reach their limit";
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_EQ(at_top, 13594U); // the requirement's count over its ramp of 1,048,576 frames
#endif
        const double      g    = controlled_g<q31>(to.lowest(), to.factor());
        const std::size_t rest = frames_to_rest<q31>(g, 0.5);
        std::size_t       last = 0;
        for (std::size_t n = 0; n < rest + 10000; ++n) {
            if (one.frame(0, c) != 0) {
                last = n;
            }
        }
        EXPECT_LT(last, rest) << "the output has not come back to 0";
    }

    // --- The controlled design ---------------------------------------------------------------

    // from_spec(spec, range) makes the spec's design at its own corner and holds the range: a member
    // left at 0 is the spec's frequency, so a range of one point is the design's own numbers, its
    // latency, tails and residue those of svf_design::from_spec(spec); the rest is the spec's corner;
    // in float and double the clamp's values are twice the ends, of Nyquist.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-001, scope=function)
    TYPED_TEST(svf_control_formats, ARangeOfOnePointIsTheDesign) {
        using sample = TypeParam;
        for (const svf_response r : svf_reference::every_response) {
            const auto s     = spec<sample>(r, 0.03, 2.0, 6.0, 0.4);
            const auto inner = catenae::svf_design<sample, 1>::from_spec(s);
            ASSERT_TRUE(inner.has_value()) << svf_reference::name_of(r);
            const auto d = design_t<sample>::from_spec(s, catenae::svf_control_range<sample>{});
            ASSERT_TRUE(d.has_value()) << svf_reference::name_of(r);
            EXPECT_EQ(d->lowest(), d->rest());
            EXPECT_EQ(d->highest(), d->rest());
            EXPECT_EQ(d->rest(), control_of<sample>(static_cast<double>(s.frequency))) << svf_reference::name_of(r);
            EXPECT_TRUE(std::memcmp(&d->design().rows(), &inner->rows(), sizeof inner->rows()) == 0);
            EXPECT_EQ(d->tail_frames(), inner->tail_frames()) << svf_reference::name_of(r);
            EXPECT_EQ(d->practical_tail_frames(), inner->practical_tail_frames()) << svf_reference::name_of(r);
            if constexpr (!is_fixed<sample>) {
                EXPECT_EQ(d->latency().nominal, inner->latency().nominal) << svf_reference::name_of(r);
                EXPECT_EQ(d->latency().deviation, inner->latency().deviation) << svf_reference::name_of(r);
            }
        }
        using real   = typename catenae::svf_control_range<sample>::real;
        const auto d = design_t<sample>::from_spec(
            spec<sample>(svf_response::lowpass, 0.05),
            catenae::svf_control_range<sample>{}.with_lowest_frequency(static_cast<real>(0.01)));
        ASSERT_TRUE(d.has_value());
        EXPECT_EQ(d->highest(), d->rest()) << "a highest left at 0 is the spec's own";
        EXPECT_LT(d->lowest(), d->rest());
    }

    // from_spec() refuses the spec's own refusals, a range member that is not a number, and a range
    // outside the designer's bounds or not holding the spec's corner; and a shelf's range either of
    // whose ends, its row's `g` times or over the root of its gain, leaves the designer's bounds.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-002, scope=function)
    TYPED_TEST(svf_control_formats, WhatMakeRefusesOverARange) {
        using sample       = TypeParam;
        using real         = typename catenae::svf_control_range<sample>::real;
        using range        = catenae::svf_control_range<sample>;
        const auto at      = [](double x) { return static_cast<real>(x); };
        const auto lp      = spec<sample>(svf_response::lowpass, 0.05);
        const auto refused = catenae::svf_design<sample, 1>::from_spec(spec<sample>(svf_response::lowpass, 0.05, -1.0));
        ASSERT_FALSE(refused.has_value());
        EXPECT_EQ(design_t<sample>::from_spec(spec<sample>(svf_response::lowpass, 0.05, -1.0), range{}).error(),
                  refused.error());
        const real nan = std::numeric_limits<real>::quiet_NaN();
        EXPECT_EQ(design_t<sample>::from_spec(lp, range{nan, at(0.1)}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(design_t<sample>::from_spec(lp, range{at(0.01), std::numeric_limits<real>::infinity()}).error(),
                  catenae::status::invalid_argument);
        EXPECT_EQ(design_t<sample>::from_spec(lp, range{at(0.06), at(0.1)}).error(), catenae::status::out_of_range);
        EXPECT_EQ(design_t<sample>::from_spec(lp, range{at(0.01), at(0.04)}).error(), catenae::status::out_of_range);
        EXPECT_EQ(design_t<sample>::from_spec(lp, range{at(-0.01), at(0.1)}).error(), catenae::status::out_of_range);
        EXPECT_EQ(design_t<sample>::from_spec(lp, range{at(0.01), at(0.5)}).error(), catenae::status::out_of_range);
        EXPECT_EQ(design_t<sample>::from_spec(lp, range{catenae::svf_min_frequency<sample> / real{2}, at(0.1)}).error(),
                  catenae::status::out_of_range);
        EXPECT_TRUE(design_t<sample>::from_spec(
                        lp, range{catenae::svf_min_frequency<sample>, catenae::svf_max_frequency<sample>})
                        .has_value()
                    || is_fixed<sample>);
        // A high shelf of +24 dB: its row's g is the corner's times 4, so its range stops below the
        // upper bound's corner by that factor.
        const auto shelf = spec<sample>(svf_response::high_shelf, 0.05, 0.7071, 24.0);
        EXPECT_TRUE(design_t<sample>::from_spec(shelf, range{at(0.01), at(0.2)}).has_value());
        EXPECT_EQ(design_t<sample>::from_spec(shelf, range{at(0.01), catenae::svf_max_frequency<sample>}).error(),
                  catenae::status::out_of_range);
        const auto low_shelf = spec<sample>(svf_response::low_shelf, 0.05, 0.7071, 24.0);
        EXPECT_EQ(design_t<sample>::from_spec(low_shelf, range{catenae::svf_min_frequency<sample>, at(0.1)}).error(),
                  catenae::status::out_of_range);
    }

    // In fixed point a control is a q31 word: a range's lowest rounded up, its highest down, the
    // rest corner to the nearest and then into them; a range of one point is the nearest word to
    // twice it. The words of a range are those of each of its ends alone.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-003, scope=function)
    TEST(svf_control, AFixedRangesWordsAreItsEndsRounded) {
        const auto check = [](double lowest, double highest, double rest) {
            const auto   d  = ranged<q31, 1>(spec<q31>(svf_response::lowpass, rest), lowest, highest);
            const double lo = 2.0 * static_cast<double>(static_cast<float>(lowest)) * 2147483648.0;
            const double hi = 2.0 * static_cast<double>(static_cast<float>(highest)) * 2147483648.0;
            const double re = 2.0 * static_cast<double>(static_cast<float>(rest)) * 2147483648.0;
            EXPECT_EQ(d.lowest(), static_cast<std::int32_t>(std::ceil(lo))) << lowest;
            EXPECT_EQ(d.highest(), static_cast<std::int32_t>(std::floor(hi))) << highest;
            EXPECT_EQ(d.rest(), std::clamp(static_cast<std::int32_t>(std::nearbyint(re)), d.lowest(), d.highest()))
                << rest;
        };
        check(0.0001, 0.49, 0.01);
        check(0.001234567, 0.2345678, 0.0123456789);
        check(0.1, 0.1000001, 0.10000005);
        const auto one = ranged<q31, 1>(spec<q31>(svf_response::lowpass, 0.0123456789), 0.0, 0.0);
        EXPECT_EQ(one.lowest(), one.highest());
        EXPECT_EQ(one.rest(),
                  static_cast<std::int32_t>(std::nearbyint(2.0 * static_cast<double>(0.0123456789f) * 2147483648.0)));
        const auto widest = ranged<q31, 1>(spec<q31>(svf_response::lowpass, 0.1), 0.0001, 0.49);
        EXPECT_EQ(widest.highest(), 2104534016);
    }

    /// What the search of the Promise found over one design: the corners from_spec() refuses alone, the
    /// ranges it tried and accepted, and those accepted with a refused corner inside.
    struct promise_found {
        std::size_t corners  = 0;
        std::size_t refused  = 0;
        std::size_t ranges   = 0;
        std::size_t accepted = 0;
        std::size_t broken   = 0;
    };

    /// The corners `per_octave` to the octave from `lowest` to at most `highest`.
    inline std::vector<double> promise_corners(double lowest, double highest, int per_octave) {
        std::vector<double> corners;
        for (int i = 0;; ++i) {
            const double c = lowest * std::pow(2.0, static_cast<double>(i) / per_octave);
            if (c > highest) {
                return corners;
            }
            corners.push_back(c);
        }
    }

    /// The ranges beside corner `i`, which from_spec() refuses alone: of five widths ending beside it on
    /// either side, and, from the corner below it, over its run of refused corners three ways
    /// wider.
    inline void promise_ranges_beside(const std::vector<int>& ok, int i, int per_octave,
                                      std::vector<std::pair<int, int>>& ranges) {
        const int  n      = static_cast<int>(ok.size());
        const bool starts = i > 0 && ok[static_cast<std::size_t>(i - 1)] != 0;
        const bool ends   = i + 1 < n && ok[static_cast<std::size_t>(i + 1)] != 0;
        for (const int w : {1, per_octave / 64, per_octave / 16, per_octave / 4, per_octave}) {
            if (starts && i - 1 - w >= 0) {
                ranges.emplace_back(i - 1 - w, i - 1);
            }
            if (ends && i + 1 + w < n) {
                ranges.emplace_back(i + 1, i + 1 + w);
            }
        }
        if (!starts) {
            return;
        }
        int j = i;
        while (j + 1 < n && ok[static_cast<std::size_t>(j + 1)] == 0) {
            ++j;
        }
        for (const int w : {0, 8, 64}) {
            if (i - 1 - w >= 0 && j + 1 + w < n) {
                ranges.emplace_back(i - 1 - w, j + 1 + w);
            }
        }
    }

    /// The ranges the search tries: `randoms` at random, of a 16th of an octave to all of the
    /// corners, then those beside each corner from_spec() refuses alone.
    inline std::vector<std::pair<int, int>> promise_ranges(const std::vector<int>& ok, int per_octave, int randoms) {
        const int                        n = static_cast<int>(ok.size());
        std::vector<std::pair<int, int>> ranges;
        std::mt19937                     pick(5);
        const int                        least = std::max(per_octave / 16, 1);
        for (int r = 0; r < randoms && n > least; ++r) {
            const int width = least + static_cast<int>(pick() % static_cast<unsigned>(n - least));
            const int first = static_cast<int>(pick() % static_cast<unsigned>(n - width));
            ranges.emplace_back(first, first + width);
        }
        for (int i = 0; i < n; ++i) {
            if (ok[static_cast<std::size_t>(i)] == 0) {
                promise_ranges_beside(ok, i, per_octave, ranges);
            }
        }
        return ranges;
    }

    /// Whether a corner from `a` to `b` is one from_spec() refuses alone.
    inline bool holds_refused(const std::vector<int>& ok, int a, int b) {
        for (int i = a; i <= b; ++i) {
            if (ok[static_cast<std::size_t>(i)] == 0) {
                return true;
            }
        }
        return false;
    }

    /// The Promise's search over one design: from_spec() alone at every corner `per_octave` to the
    /// octave from `lowest` to `highest`, then over ranges of those corners: `randoms` at random, of
    /// a 16th of an octave to all of them; each ending beside a corner from_spec() refuses, of five
    /// widths either side; and each over a run of refused corners from the corner beside it on
    /// either side, three ways wider. A range accepted with a corner inside that is refused alone
    /// breaks the Promise.
    template <typename S, std::size_t Sections>
    promise_found promise_search(catenae::svf_spec<S> sp, double lowest, double highest, int per_octave, int randoms) {
        const std::vector<double> corners = promise_corners(lowest, highest, per_octave);
        std::vector<int>          ok(corners.size());
        promise_found             found;
        found.corners = corners.size();
        for (std::size_t i = 0; i < corners.size(); ++i) {
            sp.frequency = static_cast<float>(corners[i]);
            ok[i]        = design_t<S, Sections>::from_spec(sp, catenae::svf_control_range<S>{}).has_value() ? 1 : 0;
            found.refused += ok[i] != 0 ? 0U : 1U;
        }
        for (const auto& [a, b] : promise_ranges(ok, per_octave, randoms)) {
            // The rest at an end from_spec() accepts alone.
            const std::size_t rest =
                ok[static_cast<std::size_t>(a)] != 0 ? static_cast<std::size_t>(a) : static_cast<std::size_t>(b);
            if (ok[rest] == 0) {
                continue;
            }
            ++found.ranges;
            sp.frequency = static_cast<float>(corners[rest]);
            const auto d = design_t<S, Sections>::from_spec(
                sp, catenae::svf_control_range<S>{static_cast<float>(corners[static_cast<std::size_t>(a)]),
                                                  static_cast<float>(corners[static_cast<std::size_t>(b)])});
            if (d.has_value()) {
                ++found.accepted;
                found.broken += holds_refused(ok, a, b) ? 1U : 0U;
            }
        }
        return found;
    }

#if defined(CATENAE_TEST_EMULATED)
    constexpr int promise_per_octave = 16;
    constexpr int promise_randoms    = 20;
#else
    constexpr int promise_per_octave = 1920;
    constexpr int promise_randoms    = 300;
#endif

    /// One design's search, printed, against the Promise, and on a hosted leg its counts of
    /// ranges tried and accepted, whose sums over the six searches are the requirement's 1,798
    /// and 648.
    void promise_holds(const char* name, const promise_found& f, std::size_t ranges, std::size_t accepted) {
        std::printf("%-46s %zu corners, %zu refused alone; %zu ranges, %zu accepted, %zu holding a refused corner\n",
                    name, f.corners, f.refused, f.ranges, f.accepted, f.broken);
        EXPECT_EQ(f.broken, 0U) << name;
        EXPECT_GT(f.accepted, 0U) << name;
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_EQ(f.ranges, ranges) << name;
        EXPECT_EQ(f.accepted, accepted) << name;
#else
        static_cast<void>(ranges);
        static_cast<void>(accepted);
#endif
    }

    // At no steady corner inside a range a fixed-point from_spec() accepts is the sum from_spec() itself
    // counts past its limit: a search through the library's own from_spec() over designs near their
    // limits finds no accepted range with a corner inside that from_spec() refuses alone, at corners
    // 1,920 to the octave from 0.05 to 0.49 of the rate. Here q15: the witness of the design's
    // search, a morph of two sections at a resonance of 0.977515 and a position of 0.08, which a
    // margin of 1/32 accepted over 0.053785 to 0.254925 of the rate and which is refused there,
    // and a low-pass of Q 22. It prints what each search tried.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-004, scope=function)
    TEST(svf_control, NoAcceptedRangeHoldsACornerMakeRefusesInQ15) {
        const auto witness =
            design_t<q15, 2>::from_spec(spec<q15>(svf_response::morph, 0.1, 0.7071, 0.0, 0.08, 0.977515),
                                        catenae::svf_control_range<q15>{0.053785f, 0.254925f});
        EXPECT_FALSE(witness.has_value()) << "the witness of the margin is accepted";
        promise_holds("q15 morph, 2 sections, 0.977515 at 0.08",
                      promise_search<q15, 2>(spec<q15>(svf_response::morph, 0.1, 0.7071, 0.0, 0.08, 0.977515), 0.05,
                                             0.49, promise_per_octave, promise_randoms),
                      303, 95);
#if !defined(CATENAE_TEST_EMULATED)
        promise_holds("q15 low-pass, Q 22",
                      promise_search<q15, 1>(spec<q15>(svf_response::lowpass, 0.1, 22.0), 0.05, 0.49,
                                             promise_per_octave, promise_randoms),
                      294, 99);
#endif
    }

    // The same search in q31: a low-pass of Q 91, and a high shelf of +24 dB at Q 91, whose
    // fractions are counted where its row's `g` is at them. It prints what each tried.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-004, scope=function)
    TEST(svf_control, NoAcceptedRangeHoldsACornerMakeRefusesInQ31) {
        promise_holds("q31 low-pass, Q 91",
                      promise_search<q31, 1>(spec<q31>(svf_response::lowpass, 0.1, 91.0), 0.05, 0.49,
                                             promise_per_octave, promise_randoms),
                      304, 99);
#if !defined(CATENAE_TEST_EMULATED)
        promise_holds("q31 high shelf, Q 91, +24 dB",
                      promise_search<q31, 1>(spec<q31>(svf_response::high_shelf, 0.1, 91.0, 24.0), 0.05, 0.4,
                                             promise_per_octave, promise_randoms),
                      290, 53);
#endif
    }

#if !defined(CATENAE_TEST_EMULATED)
    // The same search over cuts whose order is in the spec, at resonances where the section that passes its input
    // passes its limit before the order's own do, at some corners and not at others, so that a count without it
    // accepts ranges that hold a refused corner; and over a cut of three sections. It prints what each tried.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-014, scope=function)
    TEST(svf_control, NoAcceptedRangeOfAnOrderInTheSpecHoldsACornerItIsRefusedAt) {
        const auto q15_low  = spec<q15>(svf_response::lowpass, 0.1);
        const auto q15_high = spec<q15>(svf_response::highpass, 0.1);
        const auto q31_low  = spec<q31>(svf_response::lowpass, 0.1);
        promise_holds(
            "q15 low-pass of order 3, 4 sections, 0.938",
            promise_search<q15, 4>(q15_low.with_order(3U).with_resonance(0.938f), 0.05, 0.49, 480, promise_randoms),
            317, 56);
        promise_holds(
            "q15 low-pass of order 5, 4 sections, 0.935",
            promise_search<q15, 4>(q15_low.with_order(5U).with_resonance(0.935f), 0.05, 0.49, 480, promise_randoms),
            317, 98);
        promise_holds(
            "q15 high-pass of order 5, 4 sections, 0.935",
            promise_search<q15, 4>(q15_high.with_order(5U).with_resonance(0.935f), 0.05, 0.49, 480, promise_randoms),
            317, 6);
        promise_holds(
            "q31 low-pass of order 3, 4 sections, 0.9846",
            promise_search<q31, 4>(q31_low.with_order(3U).with_resonance(0.9846f), 0.05, 0.49, 480, promise_randoms),
            317, 101);
        promise_holds("q15 low-pass, 3 sections, 0.96",
                      promise_search<q15, 3>(q15_low.with_resonance(0.96f), 0.05, 0.49, 480, promise_randoms), 301,
                      140);
    }
#endif

    // The same search over cascades of two sections: a q31 morph at a resonance of 1 and a
    // position of 0.34, and a q15 band-pass at a resonance of 0.97. It prints what each tried.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-004, scope=function)
    TEST(svf_control, NoAcceptedRangeOfACascadeHoldsACornerMakeRefuses) {
#if defined(CATENAE_TEST_EMULATED)
        promise_holds("q15 band-pass, 2 sections, 0.97",
                      promise_search<q15, 2>(spec<q15>(svf_response::bandpass, 0.1, 0.7071, 0.0, 0.0, 0.97), 0.2, 0.49,
                                             promise_per_octave, promise_randoms),
                      303, 99);
#else
        promise_holds("q31 morph, 2 sections, 1.0 at 0.34",
                      promise_search<q31, 2>(spec<q31>(svf_response::morph, 0.1, 0.7071, 0.0, 0.34, 1.0), 0.05, 0.49,
                                             promise_per_octave, promise_randoms),
                      304, 203);
        promise_holds("q15 band-pass, 2 sections, 0.97",
                      promise_search<q15, 2>(spec<q15>(svf_response::bandpass, 0.1, 0.7071, 0.0, 0.0, 0.97), 0.05, 0.49,
                                             promise_per_octave, promise_randoms),
                      303, 99);
#endif
    }


    /// tan(pi c / 2) in long double, by its cotangent above c = 1/2 so that 1 - c is exact.
    inline long double tan_half_pi(long double c) {
        const long double pi = 3.141592653589793238462643383279502884L;
        return c > 0.5L ? 1.0L / std::tan(pi * (1.0L - c) / 2.0L) : std::tan(pi * c / 2.0L);
    }

    // `g` by the fit of a control c, a fraction of Nyquist, against the tangent of pi c / 2. In
    // float over every float c from 2e-4 to 0.9998: within 4.62 of 2^-24 of itself, 4.608 the
    // largest. In q31 over a word in every 1,021 of the clamp's widest range, Q5.26's word of
    // c in q31: within 0.59 of its last bit up to a quarter of the rate and 19.4 above, 9.2e-9 of
    // `g`, never falling from a word to the next. In double, where long double holds the tangent
    // to 2^-63, over 2,000,000 doubles from 2e-5 to 0.99998: within 4.4 of 2^-53. It prints each.
    // The fit in float and double is the public `svf_fit_g`, usable in a constant expression.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-009, CAT-SVF-CONTROLLED-DESIGN-010, scope=function)
    TEST(svf_control, TheFitIsTheTangentWithinItsError) {
        // The fit is public and a constant expression: tan(pi / 8) is 0.41421356.
        constexpr float eighth = catenae::svf_fit_g(0.25f);
        static_assert(eighth > 0.414213f && eighth < 0.414214f, "the fit at a quarter of Nyquist");
#if defined(CATENAE_TEST_EMULATED)
        const std::uint32_t float_stride = 65537, word_stride = 1048573, doubles = 2000;
#else
        const std::uint32_t float_stride = 1, word_stride = 1021, doubles = 2000000;
#endif
        const float   least = 0.0002f, most = 0.9998f;
        std::uint32_t first = 0, last = 0;
        std::memcpy(&first, &least, sizeof first);
        std::memcpy(&last, &most, sizeof last);
        double worst_float = 0.0;
        for (std::uint32_t bits = first; bits <= last; bits += float_stride) {
            float c;
            std::memcpy(&c, &bits, sizeof c);
            const long double t = tan_half_pi(static_cast<long double>(c));
            const long double g = static_cast<long double>(catenae::svf_fit_g(c));
            worst_float         = std::max(worst_float, static_cast<double>(std::fabs(g / t - 1.0L)) * 16777216.0);
            if (last - bits < float_stride) {
                break;
            }
        }
        std::printf("float: the fit within %.4f of 2^-24 of the tangent\n", worst_float);
        EXPECT_LE(worst_float, 4.6085); // the requirement's 4.608, to its last digit
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(worst_float, 4.608, 0.0005);
#endif
        double       low_bits = 0.0, high_bits = 0.0, high_part = 0.0;
        std::int32_t before = 0;
        bool         falls  = false;
        for (std::uint32_t w = static_cast<std::uint32_t>(catenae::detail::k_svf_least_control); w <= 2104534016u;
             w += word_stride) {
            const auto         c   = static_cast<std::int32_t>(w);
            const std::int32_t g   = catenae::detail::svf_fit_g_q26(c);
            const long double  t   = tan_half_pi(static_cast<long double>(c) / 2147483648.0L) * 67108864.0L;
            const double       off = static_cast<double>(std::fabs(static_cast<long double>(g) - t));
            if (w <= 1073741824u) {
                low_bits = std::max(low_bits, off);
            }
            else {
                high_bits = std::max(high_bits, off);
                high_part = std::max(high_part, off / static_cast<double>(t));
            }
            falls  = falls || catenae::detail::svf_fit_g_q26(c + 1) < g || g < before;
            before = g;
            if (2104534016u - w < word_stride) {
                break;
            }
        }
        std::printf("q31: the fit within %.4f of Q5.26's last bit to a quarter of the rate, %.3f above it, %.3g of g\n",
                    low_bits, high_bits, high_part);
        // The requirement's figures, each to its last digit: 0.577 of the last bit to a quarter
        // of the rate, 18.03 above it, 8.53e-9 of g.
        EXPECT_LE(low_bits, 0.5775);
        EXPECT_LE(high_bits, 18.035);
        EXPECT_LE(high_part, 8.535e-9);
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(low_bits, 0.577, 0.0005);
        EXPECT_NEAR(high_bits, 18.03, 0.005);
        EXPECT_NEAR(high_part, 8.53e-9, 0.005e-9);
#endif
        EXPECT_FALSE(falls) << "the fit fell from a word to the next";
        if (std::numeric_limits<long double>::digits >= 64) {
            catenae_test::signal pick(0x9e3779b9u);
            double               worst_double = 0.0;
            for (std::uint32_t i = 0; i < doubles; ++i) {
                const double u = 0.5 * (pick.next<double>() + 1.0);
                const double c =
                    i % 2 == 0 ? 2e-5 * std::pow(0.99998 / 2e-5, u) : 1.0 - 2e-5 * std::pow((1.0 - 2e-5) / 2e-5, u);
                const long double t = tan_half_pi(static_cast<long double>(c));
                const long double g = static_cast<long double>(catenae::svf_fit_g(c));
                worst_double =
                    std::max(worst_double, static_cast<double>(std::fabs(g / t - 1.0L)) * 9007199254740992.0);
            }
            std::printf("double: the fit within %.4f of 2^-53 of the tangent over %" PRIu32 " doubles\n", worst_double,
                        doubles);
            EXPECT_LE(worst_double, 4.205); // the requirement's 4.20, to its last digit
#if !defined(CATENAE_TEST_EMULATED)
            EXPECT_NEAR(worst_double, 4.20, 0.005);
#endif
        }
        else {
            std::printf("double: not measured, long double holds %d digits here\n",
                        std::numeric_limits<long double>::digits);
        }
    }

    /// A range's report points, as the requirement lists them: its ends, two to the octave down
    /// from the upper end, and the corner at which the row's `g` is 1 where the range holds it.
    template <typename R>
    std::vector<R> report_points(R lowest, R highest, R unit_corner) {
        std::vector<R> at     = {lowest, highest};
        R              octave = highest;
        for (int j = 1;; ++j) {
            if (j % 2 == 0) {
                octave = octave * R{0.5};
            }
            const R point = j % 2 == 0 ? octave : octave * static_cast<R>(0.70710678118654752);
            if (!(point > lowest)) {
                break;
            }
            at.push_back(point);
        }
        if (lowest < unit_corner && unit_corner < highest) {
            at.push_back(unit_corner);
        }
        return at;
    }

    // A controlled design reports over its range: its latency nominal at the rest corner and its
    // deviation the least that covers the design's latency band at each report point, its tails
    // and its residue the largest there, each point's design the one svf_design::from_spec() makes at
    // that corner. A band-pass of Q 10 over 0.05 to 0.45 of the rate reports 54.852 frames of
    // deviation, resting at either end. It prints the examples.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-006, scope=function)
    TYPED_TEST(svf_control_formats, WhatAControlledDesignReportsIsTheLargestOverItsPoints) {
        using sample = TypeParam;
        if constexpr (!is_fixed<sample>) {
            using real = sample;
            struct example {
                svf_response r;
                double       q, gain, lowest, highest, rest;
            };
            const std::vector<example> examples = {
                {svf_response::bandpass, 10.0, 0.0, 0.05, 0.45, 0.05},
                {svf_response::bandpass, 10.0, 0.0, 0.05, 0.45, 0.45},
                {svf_response::lowpass, 10.0, 0.0, 0.001, 0.1, 0.001},
                {svf_response::lowpass, 0.5, 0.0, 0.2, 0.3, 0.25},
                {svf_response::high_shelf, 0.7071, 12.0, 0.01, 0.2, 0.05},
                {svf_response::notch, 3.0, 0.0, 0.002, 0.4, 0.1},
            };
            for (const example& e : examples) {
                const auto s      = spec<sample>(e.r, e.rest, e.q, e.gain);
                const auto d      = ranged<sample, 1>(s, e.lowest, e.highest);
                const real lo     = d.lowest() / real{2};
                const real hi     = d.highest() / real{2};
                const real factor = d.factor();
                const real unit =
                    factor < real{1} || factor > real{1}
                        ? static_cast<real>(std::atan(1.0 / static_cast<double>(factor)) / svf_reference::pi)
                        : real{0.25};
                const auto rest = catenae::svf_design<sample, 1>::from_spec(s);
                ASSERT_TRUE(rest.has_value());
                double      deviation = static_cast<double>(rest->latency().deviation);
                std::size_t tail = 0, practical = 0;
                float       residue = 0.0f;
                for (const real at : report_points<real>(lo, hi, unit)) {
                    auto there_spec      = s;
                    there_spec.frequency = at;
                    const auto there     = catenae::svf_design<sample, 1>::from_spec(there_spec);
                    ASSERT_TRUE(there.has_value()) << static_cast<double>(at);
                    const float apart = std::fabs(there->latency().nominal - rest->latency().nominal);
                    deviation         = std::max(deviation, static_cast<double>(apart + there->latency().deviation));
                    tail              = std::max(tail, there->tail_frames());
                    practical         = std::max(practical, there->practical_tail_frames());
                    residue           = std::max(residue, there->flush_residue());
                }
                EXPECT_EQ(d.latency().nominal, rest->latency().nominal);
                // The designs at the points have the designer's `g` and the stage the fit's, a last
                // bit apart at some corners: the deviation is exactly that of the words that run
                // (test_response_kernel.cpp), and the designs' to what that bit moves.
                EXPECT_NEAR(static_cast<double>(d.latency().deviation), deviation, 1e-3 * deviation)
                    << svf_reference::name_of(e.r);
                EXPECT_EQ(d.tail_frames(), tail) << svf_reference::name_of(e.r);
                EXPECT_EQ(d.practical_tail_frames(), practical) << svf_reference::name_of(e.r);
                EXPECT_EQ(d.flush_residue(), residue) << svf_reference::name_of(e.r);
                std::printf("%s: %s of Q %g over %g to %g at rest at %g: latency %.4f, deviation %.3f, tails %zu and "
                            "%zu, residue %.3g\n",
                            std::is_same<sample, float>::value ? "float" : "double", svf_reference::name_of(e.r), e.q,
                            e.lowest, e.highest, e.rest, static_cast<double>(d.latency().nominal),
                            static_cast<double>(d.latency().deviation), d.tail_frames(), d.practical_tail_frames(),
                            static_cast<double>(d.flush_residue()));
            }
            const auto band = ranged<sample, 1>(spec<sample>(svf_response::bandpass, 0.05, 10.0), 0.05, 0.45);
            EXPECT_NEAR(static_cast<double>(band.latency().deviation), 54.852, 0.001);
#if !defined(CATENAE_TEST_EMULATED)
            // The requirement's figures, each to its last digit: the band-pass's 54.852 frames at
            // rest at either end, and the low-pass's 3,167.544 in float and 3,167.204 in double, whose
            // words round otherwise.
            const auto upper = ranged<sample, 1>(spec<sample>(svf_response::bandpass, 0.45, 10.0), 0.05, 0.45);
            const auto low   = ranged<sample, 1>(spec<sample>(svf_response::lowpass, 0.001, 10.0), 0.001, 0.1);
            EXPECT_NEAR(static_cast<double>(band.latency().deviation), 54.852, 0.0005);
            EXPECT_NEAR(static_cast<double>(upper.latency().deviation), 54.852, 0.0005);
            // The float figure rests on how g rounds, so it is held to its last digit where it was
            // measured, x86-64 with glibc's tanf, and elsewhere to float's own departure.
            const bool is_float = std::is_same<sample, float>::value;
#if defined(__x86_64__) && defined(__GLIBC__)
            constexpr double tolerance = 0.0005;
#else
            constexpr double tolerance = std::is_same<sample, float>::value ? 4.0 : 0.0005;
#endif
            EXPECT_NEAR(static_cast<double>(low.latency().deviation), is_float ? 3167.544 : 3167.204, tolerance);
#endif
        }
        else {
            // In fixed point the tails and the residue are the words' at each point's control,
            // which the designer counts; a range of one point is the design's (above), and a
            // wider range reports no less than either of its ends alone.
            for (const svf_response r : {svf_response::lowpass, svf_response::bandpass, svf_response::allpass}) {
                const auto wide = ranged<sample, 1>(spec<sample>(r, 0.02, 3.0), 0.01, 0.2);
                for (const double end : {0.01, 0.2}) {
                    const auto alone = ranged<sample, 1>(spec<sample>(r, end, 3.0), 0.0, 0.0);
                    EXPECT_GE(wide.tail_frames(), alone.tail_frames()) << svf_reference::name_of(r) << " at " << end;
                    EXPECT_GE(wide.practical_tail_frames(), alone.practical_tail_frames()) << svf_reference::name_of(r);
                    EXPECT_GE(wide.flush_residue(), alone.flush_residue()) << svf_reference::name_of(r);
                }
            }
        }
    }

    // A shelf's row holds `g` times or over the root of its gain, so a shelf's range is narrower
    // by that factor: a high shelf of +24 dB, whose factor is 10^(24/80), about 1.995, reaches up
    // only to the corner whose fit `g` times it is the format's greatest, and a low shelf of
    // +24 dB down only to the corner whose `g` over it is its least. from_spec() accepts a range to just inside that
    // corner and refuses one past it. It prints the two corners.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-005, scope=function)
    TYPED_TEST(svf_control_formats, AShelfsRangeIsNarrowerByItsFactor) {
        using sample    = TypeParam;
        using real      = typename catenae::svf_control_range<sample>::real;
        const auto edge = [](svf_response r, bool upper) {
            // The corner from_spec() accepts to, by bisection on the range's free end.
            double     in     = 0.1;
            double     out    = upper ? static_cast<double>(catenae::svf_max_frequency<sample>)
                                      : static_cast<double>(catenae::svf_min_frequency<sample>);
            const auto try_at = [&](double at) {
                const auto s = spec<sample>(r, 0.1, 0.7071, 24.0);
                const auto range =
                    upper ? catenae::svf_control_range<sample>{static_cast<real>(0.1), static_cast<real>(at)}
                          : catenae::svf_control_range<sample>{static_cast<real>(at), static_cast<real>(0.1)};
                return design_t<sample>::from_spec(s, range).has_value();
            };
            if (try_at(out)) {
                return out;
            }
            for (int i = 0; i < 40; ++i) {
                const double mid         = 0.5 * (in + out);
                (try_at(mid) ? in : out) = mid;
            }
            return in;
        };
        const double a         = std::pow(10.0, 24.0 / 80.0); // the root of A, A = 10^(gain / 40)
        const double g_high    = static_cast<double>(catenae::detail::k_svf_g_high<sample>);
        const double g_low     = static_cast<double>(catenae::detail::k_svf_g_low<sample>);
        const double up        = edge(svf_response::high_shelf, true);
        const double down      = edge(svf_response::low_shelf, false);
        const double up_want   = std::atan(g_high / a) / svf_reference::pi;
        const double down_want = std::atan(g_low * a) / svf_reference::pi;
        std::printf("a +24 dB high shelf's range reaches up to %.7g of the rate (its g times 1.995 at %g), a low "
                    "shelf's down to %.7g (its g over 1.995 at %g)\n",
                    up, g_high, down, g_low);
        EXPECT_NEAR(up / up_want, 1.0, 2e-5);
        EXPECT_NEAR(down / down_want, 1.0, 2e-5);
#if !defined(CATENAE_TEST_EMULATED)
        // The requirement's corners as numbers, each to its last digit: a high shelf's up to
        // 0.4998005 of the rate in float, 0.49998 in double and 0.4801164 in fixed point, a low
        // shelf's down to 1.995e-4 in float and fixed point and 1.995e-5 in double.
        if constexpr (std::is_same<sample, double>::value) {
            EXPECT_NEAR(up, 0.49998, 0.000005);
            EXPECT_NEAR(down, 1.995e-5, 0.0005e-5);
        }
        else {
            EXPECT_NEAR(up, is_fixed<sample> ? 0.4801164 : 0.4998005, 0.00000005);
            EXPECT_NEAR(down, 1.995e-4, 0.0005e-4);
        }
#endif
        EXPECT_LT(up, static_cast<double>(catenae::svf_max_frequency<sample>));
        EXPECT_GT(down, static_cast<double>(catenae::svf_min_frequency<sample>));
    }

    // What the report points miss: each number is the largest over the points and not over the
    // range. Against 4,001 corners of each range, the deviation a band-pass of Q 0.5 over 0.2119 to
    // 0.42379 of the rate needs, resting at its upper end, is 7.00 % more than it reports; an
    // all-pass of four sections over 0.2 to 0.3 has a residue 1.039 times what it reports; and the
    // shelves' tails are short by at most a frame. In float; it prints each.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-007, scope=function)
    TEST(svf_control, WhatTheReportPointsMiss) {
#if defined(CATENAE_TEST_EMULATED)
        const int corners = 201;
#else
        const int corners = 4001;
#endif
        // The deviation.
        {
            const auto s    = spec<float>(svf_response::bandpass, 0.42379, 0.5);
            const auto d    = ranged<float, 1>(s, 0.2119, 0.42379);
            double     need = 0.0;
            for (int i = 0; i < corners; ++i) {
                auto at          = s;
                at.frequency     = static_cast<float>(0.2119 * std::pow(0.42379 / 0.2119, i / (corners - 1.0)));
                const auto there = catenae::svf_design<float, 1>::from_spec(at);
                ASSERT_TRUE(there.has_value());
                need = std::max(need, static_cast<double>(std::fabs(there->latency().nominal - d.latency().nominal)
                                                          + there->latency().deviation));
            }
            const double short_by = need / static_cast<double>(d.latency().deviation) - 1.0;
            std::printf("band-pass, Q 0.5, over 0.2119 to 0.42379 at rest at the upper end: reports %.4f frames of "
                        "deviation where %d corners need %.4f, %.2f %% more\n",
                        static_cast<double>(d.latency().deviation), corners, need, 100.0 * short_by);
            EXPECT_LE(short_by, 0.0701);
#if !defined(CATENAE_TEST_EMULATED)
            // The requirement's figures, each to its last digit.
            EXPECT_NEAR(static_cast<double>(d.latency().deviation), 1.3727, 0.00005);
            EXPECT_NEAR(need, 1.4688, 0.00005);
            EXPECT_NEAR(100.0 * short_by, 7.00, 0.005);
#endif
        }
        // A cascade's residue.
        {
            const auto s    = spec<float>(svf_response::allpass, 0.25, 0.7071, 0.0, 0.0, 0.5);
            const auto d    = ranged<float, 4>(s, 0.2, 0.3);
            float      most = 0.0f;
            for (int i = 0; i < corners; ++i) {
                auto at          = s;
                at.frequency     = static_cast<float>(0.2 * std::pow(1.5, i / (corners - 1.0)));
                const auto there = catenae::svf_design<float, 4>::from_spec(at);
                ASSERT_TRUE(there.has_value());
                most = std::max(most, there->flush_residue());
            }
            const double times = static_cast<double>(most) / static_cast<double>(d.flush_residue());
            std::printf("all-pass, four sections, over 0.2 to 0.3: reports a residue of %.3g where %d corners have "
                        "%.3g, %.3f times it\n",
                        static_cast<double>(d.flush_residue()), corners, static_cast<double>(most), times);
            EXPECT_LE(times, 1.041);
#if !defined(CATENAE_TEST_EMULATED)
            // The requirement's figures, each to its last digit.
            EXPECT_NEAR(static_cast<double>(d.flush_residue()), 2.89e-33, 0.005e-33);
            EXPECT_NEAR(times, 1.039, 0.0005);
#endif
        }
        // The shelves' tails.
        for (const svf_response r : {svf_response::low_shelf, svf_response::high_shelf}) {
            for (const double gain : {-24.0, -6.0, 6.0, 24.0}) {
                const auto  s    = spec<float>(r, 0.1, 0.7071, gain);
                const auto  d    = ranged<float, 1>(s, 0.05, 0.2);
                std::size_t tail = 0, practical = 0;
                for (int i = 0; i < corners; i += 4) {
                    auto at          = s;
                    at.frequency     = static_cast<float>(0.05 * std::pow(4.0, i / (corners - 1.0)));
                    const auto there = catenae::svf_design<float, 1>::from_spec(at);
                    ASSERT_TRUE(there.has_value());
                    tail      = std::max(tail, there->tail_frames());
                    practical = std::max(practical, there->practical_tail_frames());
                }
                EXPECT_LE(tail, d.tail_frames() + 1) << svf_reference::name_of(r) << " " << gain;
                EXPECT_LE(practical, d.practical_tail_frames() + 1) << svf_reference::name_of(r) << " " << gain;
            }
        }
    }


    // from_table() takes a design's values as from_spec() would hold them and refuses one that is not:
    // a value not a number, the lowest at or below 0 (in fixed point below the fit's least word),
    // the rest outside the ends, the highest at or above Nyquist (in fixed point above from_spec()'s
    // highest word), a factor not positive, or numbers not finite.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-008, scope=function)
    TEST(svf_control, FromTableRefusesWhatMakeWouldNotHold) {
        const auto d = ranged<float, 1>(spec<float>(svf_response::lowpass, 0.05), 0.01, 0.2);
        const auto e =
            design_t<float>::from_table(d.design(), d.lowest(), d.highest(), d.rest(), d.factor(), d.numbers());
        EXPECT_EQ(e.lowest(), d.lowest());
        EXPECT_EQ(e.rest(), d.rest());
        const float nan = std::numeric_limits<float>::quiet_NaN();
        const auto& in  = d.design();
        const auto& n   = d.numbers();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t<float>::from_table(in, 0.0f, 0.4f, 0.1f, 1.0f, n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t<float>::from_table(in, nan, 0.4f, 0.1f, 1.0f, n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t<float>::from_table(in, 0.02f, 0.4f, 0.01f, 1.0f, n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t<float>::from_table(in, 0.02f, 1.0f, 0.1f, 1.0f, n)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t<float>::from_table(in, 0.02f, 0.4f, 0.1f, 0.0f, n)));
        catenae::svf_numbers bad = n;
        bad.latency_deviation    = std::numeric_limits<float>::infinity();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(design_t<float>::from_table(in, 0.02f, 0.4f, 0.1f, 1.0f, bad)));
        const auto  f  = ranged<q31, 1>(spec<q31>(svf_response::lowpass, 0.05), 0.01, 0.2);
        const auto& fi = f.design();
        const auto& fn = f.numbers();
        CATENAE_EXPECT_NO_CHECK(
            static_cast<void>(design_t<q31>::from_table(fi, 32768, 2104534016, f.rest(), f.factor(), fn)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design_t<q31>::from_table(
                                                                 fi, 32767, f.highest(), f.rest(), f.factor(), fn)));
        CATENAE_EXPECT_CHECK(
            catenae::check::table_rejected,
            static_cast<void>(design_t<q31>::from_table(fi, f.lowest(), 2104534017, f.rest(), f.factor(), fn)));
        CATENAE_EXPECT_CHECK(
            catenae::check::table_rejected,
            static_cast<void>(design_t<q31>::from_table(fi, f.rest() + 1, f.highest(), f.rest(), f.factor(), fn)));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(design_t<q31>::from_table(
                                                                 fi, f.lowest(), f.highest(), f.rest(), 0, fn)));
    }

    /// The deviation a design states whose table states this one: a low-pass over a range in float, and
    /// one in q31, each with the values its from_spec() holds.
    template <typename S>
    float ranged_table_states(float deviation) noexcept {
        const auto           d = ranged<S, 1>(spec<S>(svf_response::lowpass, 0.05), 0.01, 0.2);
        catenae::svf_numbers n = d.numbers();
        n.latency_deviation    = deviation;
        return design_t<S>::from_table(d.design(), d.lowest(), d.highest(), d.rest(), d.factor(), n)
            .latency()
            .deviation;
    }

    float table_states(float deviation) noexcept {
        return ranged_table_states<float>(deviation);
    }

    float fixed_table_states(float deviation) noexcept {
        return ranged_table_states<q31>(deviation);
    }

    // A deviation that is not finite or is below 0 is refused, and one that is neither is stated, as
    // given above 0 and as 0 at -0, with the thread's flush-to-zero bits set and clear.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-008, scope=function)
    TEST(svf_control_table_deviation, IsCheckedAlikeWhateverTheFlushToZero) {
        stated_bound_support::expect_checked_alike(&table_states);
        stated_bound_support::expect_checked_alike(&fixed_table_states);
    }

    // A subnormal deviation is read by its bits: one below 0 is refused and one above 0 is stated as
    // given, whether or not the thread that makes the design flushes subnormals to zero.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-011, scope=function)
    TEST(svf_control_table_deviation, ASubnormalOneIsReadByItsBits) {
        stated_bound_support::expect_a_subnormal_is_read_by_its_bits(&table_states);
        stated_bound_support::expect_a_subnormal_is_read_by_its_bits(&fixed_table_states);
    }

    // examples/lfo_sweep.h's design, a constant: from from_spec() on the hosted Linux leg, bit for bit;
    // within a float ulp of from_spec() wherever another libm rounds tanf otherwise, and its numbers,
    // which follow g, as near. The clamp's values are twice the range's ends and the rest, which
    // no libm moves.
    //
    // @relation(CAT-SVF-CONTROLLED-DESIGN-008, scope=function)
    TEST(svf_control, TheLfoTableIsWhatMakeGives) {
        const auto ulp_apart = [](float a, float b) {
            return b >= std::nextafter(a, -std::numeric_limits<float>::infinity())
                   && b <= std::nextafter(a, std::numeric_limits<float>::infinity());
        };
        const auto near = [](float a, float b) {
            return std::fabs(static_cast<double>(a) - static_cast<double>(b))
                   <= 1e-3 * std::fabs(static_cast<double>(a));
        };
        // A tail is a count of frames: an ulp of g can move it by one.
        const auto near_frames = [](std::size_t a, std::size_t b) {
            const double apart = std::fabs(static_cast<double>(a) - static_cast<double>(b));
            return apart <= 1.0 || apart <= 1e-3 * static_cast<double>(a);
        };
        const auto made = example::lfo_design_t::from_spec(example::lfo_spec, example::lfo_range);
        ASSERT_TRUE(made.has_value());
        const auto& table = example::lfo_design;
        for (std::size_t j = 0; j < 5; ++j) {
            EXPECT_TRUE(ulp_apart(made->design().rows()[0][j], table.design().rows()[0][j]))
                << j << ": " << made->design().rows()[0][j] << " and the table's " << table.design().rows()[0][j];
        }
        EXPECT_EQ(table.ramp_frames(), made->ramp_frames());
        EXPECT_TRUE(
            catenae_test::bit_equal(std::vector<float>{table.lowest(), table.highest(), table.rest(), table.factor()},
                                    std::vector<float>{made->lowest(), made->highest(), made->rest(), made->factor()}));
        for (const auto& [rom, now] : {std::make_pair(table.numbers(), made->numbers()),
                                       std::make_pair(table.design().numbers(), made->design().numbers())}) {
            EXPECT_TRUE(near(rom.nominal_latency, now.nominal_latency)) << now.nominal_latency;
            EXPECT_TRUE(near(rom.latency_deviation, now.latency_deviation)) << now.latency_deviation;
            EXPECT_TRUE(near_frames(rom.tail_frames, now.tail_frames)) << now.tail_frames;
            EXPECT_TRUE(near_frames(rom.practical_tail_frames, now.practical_tail_frames)) << now.practical_tail_frames;
            EXPECT_TRUE(near(rom.flush_residue, now.flush_residue)) << now.flush_residue;
        }
    }

} // namespace
