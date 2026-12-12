/// @file test_iir_halfband.cpp
/// @brief The recursive half-bands' contract (include/catenae/iir_halfband.h): the machines, the
/// counts and arrival, the latency and the tails.
//
// Copyright 2026 Timothy Place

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

#include "catenae/chain.h"
#include "catenae/iir_cascade.h"
#include "catenae/iir_halfband.h"
#include "catenae_test/harness.h"
#include "test_iir_measure.h"

namespace {

    using catenae::iir_phase;

    template <typename T>
    class iir_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(iir_formats, formats, );

    template <typename S, std::size_t Ch, std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    using halfband = catenae::iir_halfband<S, Ch, catenae::ratio_t<Up, Up == 2 ? 1 : 2>, Profile, Divisor, Phase>;

    /// x through the stage from rest in calls of `per_call` frames.
    template <typename Stage, typename V>
    std::vector<V> run_stage(const std::vector<V>& x, std::size_t per_call) {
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
            const std::size_t n    = std::min(per_call, frames - done);
            const std::size_t outs = Stage::outputs_for(*st, n);
            made += stage.run(*st, ws, catenae::span<const V>(x.data() + done * ch, n * ch),
                              catenae::span<V>(y.data() + made * ch, outs * ch));
            done += n;
        }
        EXPECT_EQ(made * ch, y.size());
        return y;
    }

    template <typename S>
    std::vector<catenae::storage_t<S>> noise(std::size_t values, std::uint32_t seed) {
        catenae_test::signal               s(seed);
        std::vector<catenae::storage_t<S>> v(values);
        for (auto& x : v) {
            x = s.next<catenae::storage_t<S>>();
        }
        return v;
    }

    // ---- The machines, by the card's formula -------------------------------------------------

    /// A first-order section over a whole path signal: y = x1 + a (x - y1).
    std::vector<double> first_order(const std::vector<double>& x, double a) {
        std::vector<double> y(x.size());
        double              x1 = 0.0;
        double              y1 = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n) {
            y[n] = x1 + a * (x[n] - y1);
            x1   = x[n];
            y1   = y[n];
        }
        return y;
    }

    /// A second-order section over a whole path signal: y = c2 (x - y2) + c1 (x1 - y1) + x2.
    std::vector<double> second_order(const std::vector<double>& x, double c1, double c2) {
        std::vector<double> y(x.size());
        double              x1 = 0.0;
        double              x2 = 0.0;
        double              y1 = 0.0;
        double              y2 = 0.0;
        for (std::size_t n = 0; n < x.size(); ++n) {
            y[n] = c2 * (x[n] - y2) + c1 * (x1 - y1) + x2;
            x2   = x1;
            x1   = x[n];
            y2   = y1;
            y1   = y[n];
        }
        return y;
    }

    /// Path p of a design in variant Phase over a path signal: the nonlinear design's first-order
    /// sections p, p + 2, ...; the near-linear A1's second-order sections then its first-order one,
    /// and its A0 the delay of K path samples.
    template <typename Design, iir_phase Phase>
    std::vector<double> path(std::vector<double> x, std::size_t p) {
        if constexpr (Phase == iir_phase::nonlinear) {
            for (std::size_t i = p; i < Design::count; i += 2) {
                x = first_order(x, Design::coefficients[i]);
            }
            return x;
        }
        else {
            const auto k = static_cast<std::size_t>(Design::delay);
            if (p == 0) {
                std::vector<double> y(x.size(), 0.0);
                for (std::size_t n = k; n < x.size(); ++n) {
                    y[n] = x[n - k];
                }
                return y;
            }
            const auto n2 = static_cast<std::size_t>(Design::order / 2);
            for (std::size_t i = 0; i < n2; ++i) {
                x = second_order(x, Design::sections[2 * i], Design::sections[2 * i + 1]);
            }
            return Design::order % 2 != 0 ? first_order(x, Design::sections[2 * n2]) : x;
        }
    }

    /// One channel through the card's formula: down, y[k] = 1/2 [A0(x[2k]) + A1(x[2k - 1])]; up,
    /// y[2n] = A0(x[n]) and y[2n + 1] = A1(x[n]).
    template <typename Design, iir_phase Phase, bool Up>
    std::vector<double> by_formula(const std::vector<double>& x) {
        if constexpr (Up) {
            const std::vector<double> a0 = path<Design, Phase>(x, 0);
            const std::vector<double> a1 = path<Design, Phase>(x, 1);
            std::vector<double>       y(2 * x.size());
            for (std::size_t n = 0; n < x.size(); ++n) {
                y[2 * n]     = a0[n];
                y[2 * n + 1] = a1[n];
            }
            return y;
        }
        else {
            const std::size_t   k = (x.size() + 1) / 2;
            std::vector<double> even(k);
            std::vector<double> odd(k, 0.0);
            for (std::size_t i = 0; i < k; ++i) {
                even[i] = x[2 * i];
                odd[i]  = i == 0 ? 0.0 : x[2 * i - 1];
            }
            const std::vector<double> a0 = path<Design, Phase>(even, 0);
            const std::vector<double> a1 = path<Design, Phase>(odd, 1);
            std::vector<double>       y(k);
            for (std::size_t i = 0; i < k; ++i) {
                y[i] = 0.5 * (a0[i] + a1[i]);
            }
            return y;
        }
    }

    template <std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void machine_is_the_formula() {
        using stage                      = halfband<double, 2, Up, Profile, Divisor, Phase>;
        constexpr std::size_t     frames = 301;
        const std::vector<double> x      = noise<double>(frames * 2, 7u + Divisor);
        std::vector<double>       want(stage::outputs_from_rest(frames) * 2);
        for (std::size_t c = 0; c < 2; ++c) {
            std::vector<double> mono(frames);
            for (std::size_t n = 0; n < frames; ++n) {
                mono[n] = x[2 * n + c];
            }
            const std::vector<double> y = by_formula<typename stage::design, Phase, Up == 2>(mono);
            for (std::size_t n = 0; n < y.size(); ++n) {
                want[2 * n + c] = y[n];
            }
        }
        for (const std::size_t per_call : {std::size_t{1}, std::size_t{7}, std::size_t{64}, frames}) {
            const std::vector<double> got = run_stage<stage>(x, per_call);
            ASSERT_EQ(got.size(), want.size());
            EXPECT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(double)), 0)
                << (Phase == iir_phase::near_linear ? "near-linear" : "nonlinear") << " " << Up << " d" << Divisor
                << ", calls of " << per_call;
        }
    }

    // @relation(CAT-IIR-HALFBAND-001, scope=function)
    TEST(iir_halfband, EachMachineIsTheCardsFormula) {
        machine_is_the_formula<2, catenae::economy, 1, iir_phase::nonlinear>();
        machine_is_the_formula<1, catenae::economy, 1, iir_phase::nonlinear>();
        machine_is_the_formula<2, catenae::transparent, 2, iir_phase::nonlinear>();
        machine_is_the_formula<1, catenae::transparent, 8, iir_phase::nonlinear>();
        machine_is_the_formula<2, catenae::economy, 1, iir_phase::near_linear>();
        machine_is_the_formula<1, catenae::economy, 1, iir_phase::near_linear>();
        machine_is_the_formula<2, catenae::transparent, 1, iir_phase::near_linear>();
        machine_is_the_formula<1, catenae::super_economy, 8, iir_phase::near_linear>();
    }

    /// Each channel of a two-channel run is a one-channel run over that channel's frames.
    template <typename S, std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void channels_are_alike() {
        using v                      = catenae::storage_t<S>;
        constexpr std::size_t frames = 257;
        const std::vector<v>  x      = noise<S>(frames * 2, 31u + Up);
        const std::vector<v>  both   = run_stage<halfband<S, 2, Up, Profile, Divisor, Phase>>(x, 13);
        for (std::size_t c = 0; c < 2; ++c) {
            std::vector<v> mono(frames);
            for (std::size_t n = 0; n < frames; ++n) {
                mono[n] = x[2 * n + c];
            }
            const std::vector<v> one = run_stage<halfband<S, 1, Up, Profile, Divisor, Phase>>(mono, frames);
            for (std::size_t n = 0; n < one.size(); ++n) {
                ASSERT_EQ(std::memcmp(&both[2 * n + c], &one[n], sizeof(v)), 0) << "channel " << c << " frame " << n;
            }
        }
    }

    // @relation(CAT-IIR-HALFBAND-001, scope=function)
    TYPED_TEST(iir_formats, EveryChannelIsAlike) {
        channels_are_alike<TypeParam, 2, catenae::economy, 1, iir_phase::nonlinear>();
        channels_are_alike<TypeParam, 1, catenae::balanced, 2, iir_phase::nonlinear>();
        channels_are_alike<TypeParam, 2, catenae::transparent, 1, iir_phase::near_linear>();
        channels_are_alike<TypeParam, 1, catenae::economy, 4, iir_phase::near_linear>();
    }

    // ---- The stage contract ------------------------------------------------------------------

    template <typename Stage>
    void the_generic_tests_pass() {
        const Stage stage{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    // @relation(CAT-IIR-HALFBAND-001, CAT-IIR-HALFBAND-002, scope=function)
    TYPED_TEST(iir_formats, ItKeepsTheStageContract) {
        the_generic_tests_pass<halfband<TypeParam, 2, 2, catenae::economy, 1, iir_phase::nonlinear>>();
        the_generic_tests_pass<halfband<TypeParam, 2, 1, catenae::economy, 1, iir_phase::nonlinear>>();
        the_generic_tests_pass<halfband<TypeParam, 1, 2, catenae::transparent, 4, iir_phase::near_linear>>();
        the_generic_tests_pass<halfband<TypeParam, 2, 1, catenae::transparent, 1, iir_phase::near_linear>>();
        the_generic_tests_pass<catenae::iir_down_by<TypeParam, 2, 8>>();
        the_generic_tests_pass<catenae::iir_up_by<TypeParam, 1, 4, catenae::economy, iir_phase::near_linear>>();
        using up   = catenae::stage_traits<catenae::iir_up2<TypeParam, 2>>;
        using down = catenae::stage_traits<catenae::iir_down2<TypeParam, 2>>;
        static_assert(up::is_frame_synchronous && up::output_quantum == 2 && !up::has_exact_latency,
                      "up2: frame by frame, two a frame, no exact latency");
        static_assert(down::input_group == 2 && down::max_lead == (catenae::ratio{1, 2})
                          && down::max_shortfall == (catenae::ratio{0, 1}) && !down::has_exact_latency,
                      "down2: a lead of 1/2");
        static_assert(
            catenae::iir_up2<TypeParam, 2>::multiplies() == 4
                && catenae::iir_up2<TypeParam, 2, catenae::transparent>::multiplies() == 8
                && catenae::iir_up2<TypeParam, 2, catenae::economy, 1, iir_phase::near_linear>::multiplies() == 7
                && catenae::iir_up2<TypeParam, 2, catenae::transparent, 1, iir_phase::near_linear>::multiplies() == 19,
            "SampleRateTap's sizes at divisor 1: 4 and 8; 7 and 19 near-linear");
    }

    // ---- The latency -------------------------------------------------------------------------

    /// The up2 impulse response's centroid, sum n h[n] / sum h[n]: the group delay at DC, in its
    /// output frames.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void latency_is_the_dc_delay() {
        using up              = halfband<double, 1, 2, Profile, Divisor, Phase>;
        using down            = halfband<double, 1, 1, Profile, Divisor, Phase>;
        const std::size_t   n = up::practical_tail_frames() * 4 + 64;
        std::vector<double> x(n, 0.0);
        x[0]                          = 1.0;
        const std::vector<double> h   = run_stage<up>(x, n);
        double                    sum = 0.0;
        double                    mom = 0.0;
        for (std::size_t i = 0; i < h.size(); ++i) {
            sum += h[i];
            mom += static_cast<double>(i) * h[i];
        }
        const catenae::stage_latency l = up{}.latency();
        const catenae::stage_latency d = down{}.latency();
        EXPECT_NEAR(sum, 2.0, 1e-9) << "the interpolator's gain of 2 at DC";
        if constexpr (Phase == iir_phase::nonlinear) {
            EXPECT_NEAR(mom / sum, static_cast<double>(l.nominal), 1e-5) << "divisor " << Divisor;
        }
        else {
            EXPECT_LE(std::fabs(mom / sum - static_cast<double>(l.nominal)), static_cast<double>(l.deviation) + 1e-5)
                << "divisor " << Divisor;
            EXPECT_EQ(l.nominal, 2.0f * static_cast<float>(up::design::delay)) << "2K going up";
        }
        EXPECT_EQ(d.nominal, l.nominal / 2.0f) << "half, in a decimator's output frames";
        EXPECT_EQ(d.deviation, l.deviation / 2.0f) << "half, in a decimator's output frames";
    }

    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TEST(iir_halfband, TheLatencyIsTheDelayAtDc) {
        latency_is_the_dc_delay<catenae::super_economy, 1, iir_phase::nonlinear>();
        latency_is_the_dc_delay<catenae::economy, 1, iir_phase::nonlinear>();
        latency_is_the_dc_delay<catenae::transparent, 2, iir_phase::nonlinear>();
        latency_is_the_dc_delay<catenae::balanced, 8, iir_phase::nonlinear>();
        latency_is_the_dc_delay<catenae::economy, 1, iir_phase::near_linear>();
        latency_is_the_dc_delay<catenae::transparent, 1, iir_phase::near_linear>();
        latency_is_the_dc_delay<catenae::super_economy, 4, iir_phase::near_linear>();
    }

    // ---- The tails ---------------------------------------------------------------------------

    /// Driven at full scale, then its tail of zeros: every joint, the latch and the ring are zero,
    /// and the next outputs silence; within the residue where the card states one, in both.
    template <typename S, std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void silent_after_the_tail() {
        using stage = halfband<S, 2, Up, Profile, Divisor, Phase>;
        using v     = catenae::storage_t<S>;
        const stage           s{};
        const auto            st = std::make_unique<typename stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<stage>::reset(s, *st);
        std::vector<v> x = noise<S>(400 * 2, 5u + Divisor);
        if constexpr (std::is_floating_point<v>::value) {
            for (v& e : x) {
                e = e < v{0} ? v{-1} : v{1}; // a full-scale square-ish drive
            }
        }
        x.resize((400 + stage::tail_frames()) * 2, v{0});
        std::vector<v> y(stage::outputs_for(*st, x.size() / 2) * 2);
        static_cast<void>(
            s.run(*st, ws, catenae::span<const v>(x.data(), x.size()), catenae::span<v>(y.data(), y.size())));
        constexpr double residue = static_cast<double>(stage::flush_residue());
        for (const auto j : st->joints) {
            ASSERT_LE(std::fabs(static_cast<double>(j)), residue) << Up << " d" << Divisor;
        }
        for (const v r : st->ring) {
            ASSERT_EQ(r, v{0});
        }
        const std::vector<v> zeros(64 * 2, v{0});
        std::vector<v>       after(stage::outputs_for(*st, 64) * 2);
        static_cast<void>(s.run(*st, ws, catenae::span<const v>(zeros.data(), zeros.size()),
                                catenae::span<v>(after.data(), after.size())));
        for (const v a : after) {
            ASSERT_LE(std::fabs(static_cast<double>(a)), residue) << Up << " d" << Divisor;
        }
    }

    template <typename S, typename Profile, iir_phase Phase>
    void profile_is_silent_after_its_tails() {
        silent_after_the_tail<S, 2, Profile, 1, Phase>();
        silent_after_the_tail<S, 1, Profile, 1, Phase>();
        silent_after_the_tail<S, 2, Profile, 8, Phase>();
        silent_after_the_tail<S, 1, Profile, 8, Phase>();
    }

    // @relation(CAT-IIR-HALFBAND-002, CAT-STAGE-019, scope=function)
    TYPED_TEST(iir_formats, AfterItsTailTheStateIsZero) {
        using cycling      = catenae::iir_up2<TypeParam, 1, catenae::transparent, 1, iir_phase::near_linear>;
        constexpr bool has = cycling::flush_residue() > 0.0f;
        static_assert(has == !catenae::format_traits<TypeParam>::is_fixed_point,
                      "the floating near-linear stage at transparent, divisor 1, states a residue");
        profile_is_silent_after_its_tails<TypeParam, catenae::super_economy, iir_phase::nonlinear>();
        profile_is_silent_after_its_tails<TypeParam, catenae::transparent, iir_phase::nonlinear>();
        profile_is_silent_after_its_tails<TypeParam, catenae::economy, iir_phase::near_linear>();
        profile_is_silent_after_its_tails<TypeParam, catenae::transparent, iir_phase::near_linear>();
    }

    /// In double, the most a drive within full scale leaves after the practical tail, the worst of
    /// both directions at the divisors 1, 2, 4 and 8: a path's frame is an input frame going up and
    /// two going down.
    template <typename Profile, iir_phase Phase>
    double profile_worst_after_the_practical_tail() {
        namespace m      = catenae_test::iir_measure;
        double     worst = 0.0;
        const auto at    = [&worst](double v) { worst = std::max(worst, v); };
        at(m::worst_after_the_practical_tail<halfband<double, 1, 2, Profile, 1, Phase>, 1, 2>());
        at(m::worst_after_the_practical_tail<halfband<double, 1, 1, Profile, 1, Phase>, 2, 1>());
        at(m::worst_after_the_practical_tail<halfband<double, 1, 2, Profile, 2, Phase>, 1, 2>());
        at(m::worst_after_the_practical_tail<halfband<double, 1, 1, Profile, 2, Phase>, 2, 1>());
        at(m::worst_after_the_practical_tail<halfband<double, 1, 2, Profile, 4, Phase>, 1, 2>());
        at(m::worst_after_the_practical_tail<halfband<double, 1, 1, Profile, 4, Phase>, 2, 1>());
        at(m::worst_after_the_practical_tail<halfband<double, 1, 2, Profile, 8, Phase>, 1, 2>());
        at(m::worst_after_the_practical_tail<halfband<double, 1, 1, Profile, 8, Phase>, 2, 1>());
        return worst;
    }

    // After the practical tail, whatever a drive within full scale was, the output is 120 dB below
    // full scale. Each drive here is the worst there is, the signs of what each of its frames adds
    // to one output.
    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TEST(iir_halfband, AfterThePracticalTailAnyDriveIs120DbDown) {
        const double worst[8] = {
            profile_worst_after_the_practical_tail<catenae::super_economy, iir_phase::nonlinear>(),
            profile_worst_after_the_practical_tail<catenae::economy, iir_phase::nonlinear>(),
            profile_worst_after_the_practical_tail<catenae::balanced, iir_phase::nonlinear>(),
            profile_worst_after_the_practical_tail<catenae::transparent, iir_phase::nonlinear>(),
            profile_worst_after_the_practical_tail<catenae::super_economy, iir_phase::near_linear>(),
            profile_worst_after_the_practical_tail<catenae::economy, iir_phase::near_linear>(),
            profile_worst_after_the_practical_tail<catenae::balanced, iir_phase::near_linear>(),
            profile_worst_after_the_practical_tail<catenae::transparent, iir_phase::near_linear>()};
        std::printf("[ measured ] after the practical tail the worst drive within full scale leaves %.2f, %.2f, %.2f "
                    "and %.2f dB (nonlinear) and %.2f, %.2f, %.2f and %.2f dB (near-linear), the worst of both "
                    "directions and the four divisors at each profile\n",
                    20.0 * std::log10(worst[0]), 20.0 * std::log10(worst[1]), 20.0 * std::log10(worst[2]),
                    20.0 * std::log10(worst[3]), 20.0 * std::log10(worst[4]), 20.0 * std::log10(worst[5]),
                    20.0 * std::log10(worst[6]), 20.0 * std::log10(worst[7]));
        for (std::size_t i = 0; i < 8; ++i) {
            EXPECT_LE(worst[i], 1e-6) << i;
        }
    }

} // namespace
