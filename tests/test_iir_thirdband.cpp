/// @file test_iir_thirdband.cpp
/// @brief The recursive third-band's contract (include/catenae/iir_thirdband.h): the machines, the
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
#include "catenae/iir_thirdband.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::iir_phase;

    template <typename T>
    class iir_thirdband_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(iir_thirdband_formats, formats, );

    template <typename S, std::size_t Ch, std::uint32_t Up, typename Profile, std::uint32_t Divisor,
              iir_phase Phase = iir_phase::nonlinear>
    using thirdband = catenae::iir_thirdband<S, Ch, catenae::ratio_t<Up, Up == 3 ? 1 : 3>, Profile, Divisor, Phase>;

    constexpr iir_phase k_near = iir_phase::near_linear;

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

    /// Path p of a design in variant Phase over a path signal. Nonlinear: its first-order sections,
    /// which the table holds path after path. Near-linear: path 0 the delay of K path frames; path
    /// 1 or 2 its pad of pure delay, its second-order sections and then its first-order one.
    template <typename Design, iir_phase Phase>
    std::vector<double> path(std::vector<double> x, std::size_t p) {
        if constexpr (Phase == iir_phase::nonlinear) {
            std::size_t at = 0;
            for (std::size_t k = 0; k < p; ++k) {
                at += Design::split[k];
            }
            for (std::size_t i = 0; i < Design::split[p]; ++i) {
                x = first_order(x, Design::coefficients[at + i]);
            }
            return x;
        }
        else {
            const std::size_t   delay = p == 0 ? Design::delay : Design::pad[p - 1];
            std::vector<double> y(x.size(), 0.0);
            for (std::size_t n = delay; n < x.size(); ++n) {
                y[n] = x[n - delay];
            }
            if (p != 0) {
                const std::size_t at = p == 1 ? 0 : Design::order[0];
                const std::size_t n2 = Design::order[p - 1] / 2;
                for (std::size_t i = 0; i < n2; ++i) {
                    y = second_order(y, Design::sections[at + 2 * i], Design::sections[at + 2 * i + 1]);
                }
                if (Design::order[p - 1] % 2 != 0) {
                    y = first_order(y, Design::sections[at + 2 * n2]);
                }
            }
            return y;
        }
    }

    /// One channel through the card's formula: down, y[k] = (A0(x[3k]) + A1(x[3k - 1]) + A2(x[3k -
    /// 2])) times double's 1/3; up, y[3n + k] = A_k(x[n]).
    template <typename Design, iir_phase Phase, bool Up>
    std::vector<double> by_formula(const std::vector<double>& x) {
        if constexpr (Up) {
            std::vector<double> y(3 * x.size());
            for (std::size_t k = 0; k < 3; ++k) {
                const std::vector<double> a = path<Design, Phase>(x, k);
                for (std::size_t n = 0; n < x.size(); ++n) {
                    y[3 * n + k] = a[n];
                }
            }
            return y;
        }
        else {
            const std::size_t   outs = (x.size() + 2) / 3;
            std::vector<double> a[3];
            for (std::size_t k = 0; k < 3; ++k) {
                std::vector<double> in(outs, 0.0);
                for (std::size_t i = 0; i < outs; ++i) {
                    in[i] = 3 * i >= k ? x[3 * i - k] : 0.0;
                }
                a[k] = path<Design, Phase>(in, k);
            }
            std::vector<double> y(outs);
            for (std::size_t i = 0; i < outs; ++i) {
                y[i] = (a[0][i] + a[1][i] + a[2][i]) * (1.0 / 3.0);
            }
            return y;
        }
    }

    template <std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase = iir_phase::nonlinear>
    void machine_is_the_formula() {
        using stage                      = thirdband<double, 2, Up, Profile, Divisor, Phase>;
        constexpr std::size_t     frames = 301;
        const std::vector<double> x      = noise<double>(frames * 2, 7u + Divisor);
        std::vector<double>       want(stage::outputs_from_rest(frames) * 2);
        for (std::size_t c = 0; c < 2; ++c) {
            std::vector<double> mono(frames);
            for (std::size_t n = 0; n < frames; ++n) {
                mono[n] = x[2 * n + c];
            }
            const std::vector<double> y = by_formula<typename stage::design, Phase, Up == 3>(mono);
            ASSERT_EQ(y.size() * 2, want.size());
            for (std::size_t n = 0; n < y.size(); ++n) {
                want[2 * n + c] = y[n];
            }
        }
        for (const std::size_t chunk : {std::size_t{1}, std::size_t{7}, std::size_t{64}, frames}) {
            const std::vector<double> got = run_stage<stage>(x, chunk);
            ASSERT_EQ(got.size(), want.size());
            EXPECT_EQ(std::memcmp(got.data(), want.data(), got.size() * sizeof(double)), 0)
                << Up << " d" << Divisor << ", chunks of " << chunk;
        }
    }

    // @relation(CAT-IIR-THIRDBAND-001, scope=function)
    TEST(iir_thirdband, EachMachineIsTheCardsFormula) {
        machine_is_the_formula<3, catenae::economy, 1>();
        machine_is_the_formula<1, catenae::economy, 1>();
        machine_is_the_formula<3, catenae::transparent, 2>();
        machine_is_the_formula<1, catenae::transparent, 1>();
        // Two coefficients: path 2 has no section and is the delay of two alone.
        machine_is_the_formula<3, catenae::super_economy, 8>();
        machine_is_the_formula<1, catenae::balanced, 8>();
        // Near-linear: an odd order behind a pad (super_economy's 5 and 4, the second a frame
        // late), even orders and no pad, one first-order section a path, and the longest.
        machine_is_the_formula<3, catenae::super_economy, 1, k_near>();
        machine_is_the_formula<1, catenae::super_economy, 1, k_near>();
        machine_is_the_formula<3, catenae::economy, 1, k_near>();
        machine_is_the_formula<1, catenae::economy, 2, k_near>();
        machine_is_the_formula<3, catenae::balanced, 8, k_near>();
        machine_is_the_formula<1, catenae::balanced, 2, k_near>();
        machine_is_the_formula<3, catenae::transparent, 1, k_near>();
        machine_is_the_formula<1, catenae::transparent, 1, k_near>();
    }

    /// Each channel of a two-channel run is a one-channel run over that channel's frames.
    template <typename S, std::uint32_t Up, typename Profile, std::uint32_t Divisor,
              iir_phase Phase = iir_phase::nonlinear>
    void channels_are_alike() {
        using v                      = catenae::storage_t<S>;
        constexpr std::size_t frames = 257;
        const std::vector<v>  x      = noise<S>(frames * 2, 31u + Up);
        const std::vector<v>  both   = run_stage<thirdband<S, 2, Up, Profile, Divisor, Phase>>(x, 13);
        for (std::size_t c = 0; c < 2; ++c) {
            std::vector<v> mono(frames);
            for (std::size_t n = 0; n < frames; ++n) {
                mono[n] = x[2 * n + c];
            }
            const std::vector<v> one = run_stage<thirdband<S, 1, Up, Profile, Divisor, Phase>>(mono, frames);
            for (std::size_t n = 0; n < one.size(); ++n) {
                ASSERT_EQ(std::memcmp(&both[2 * n + c], &one[n], sizeof(v)), 0) << "channel " << c << " frame " << n;
            }
        }
    }

    // @relation(CAT-IIR-THIRDBAND-001, scope=function)
    TYPED_TEST(iir_thirdband_formats, EveryChannelIsAlike) {
        channels_are_alike<TypeParam, 3, catenae::economy, 1>();
        channels_are_alike<TypeParam, 1, catenae::balanced, 2>();
        channels_are_alike<TypeParam, 3, catenae::transparent, 1>();
        channels_are_alike<TypeParam, 1, catenae::economy, 8>();
        channels_are_alike<TypeParam, 3, catenae::super_economy, 1, k_near>();
        channels_are_alike<TypeParam, 1, catenae::balanced, 1, k_near>();
        channels_are_alike<TypeParam, 3, catenae::transparent, 1, k_near>();
        channels_are_alike<TypeParam, 1, catenae::economy, 8, k_near>();
    }

    // ---- The stage contract ------------------------------------------------------------------

    template <typename Stage>
    void the_generic_tests_pass() {
        const Stage stage{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::chunking_is_bit_exact(stage));
    }

    // @relation(CAT-IIR-THIRDBAND-001, CAT-IIR-THIRDBAND-002, scope=function)
    TYPED_TEST(iir_thirdband_formats, ItKeepsTheStageContract) {
        the_generic_tests_pass<thirdband<TypeParam, 2, 3, catenae::economy, 1>>();
        the_generic_tests_pass<thirdband<TypeParam, 2, 1, catenae::economy, 1>>();
        the_generic_tests_pass<thirdband<TypeParam, 1, 3, catenae::transparent, 4>>();
        the_generic_tests_pass<thirdband<TypeParam, 2, 1, catenae::transparent, 1>>();
        the_generic_tests_pass<thirdband<TypeParam, 1, 1, catenae::super_economy, 8>>();
        the_generic_tests_pass<thirdband<TypeParam, 2, 3, catenae::super_economy, 1, k_near>>();
        the_generic_tests_pass<thirdband<TypeParam, 2, 1, catenae::balanced, 1, k_near>>();
        the_generic_tests_pass<thirdband<TypeParam, 1, 3, catenae::transparent, 1, k_near>>();
        the_generic_tests_pass<thirdband<TypeParam, 2, 1, catenae::transparent, 2, k_near>>();
        the_generic_tests_pass<thirdband<TypeParam, 1, 1, catenae::economy, 8, k_near>>();
        // In a chain: down by 3 and up again, and beside it the stage as a chain's only one.
        the_generic_tests_pass<catenae::chain<catenae::iir_down3<TypeParam, 2>, catenae::iir_up3<TypeParam, 2>>>();
        using up   = catenae::stage_traits<catenae::iir_up3<TypeParam, 2>>;
        using down = catenae::stage_traits<catenae::iir_down3<TypeParam, 2>>;
        static_assert(up::is_frame_synchronous && up::output_quantum == 3 && !up::has_exact_latency,
                      "up3: frame by frame, three a frame, no exact latency");
        static_assert(down::input_group == 3 && down::max_lead == (catenae::ratio{2, 3})
                          && down::max_shortfall == (catenae::ratio{0, 1}) && !down::has_exact_latency,
                      "down3: a lead of 2/3");
        static_assert(catenae::iir_up3<TypeParam, 2, catenae::super_economy>::multiplies() == 6
                          && catenae::iir_up3<TypeParam, 2>::multiplies() == 7
                          && catenae::iir_up3<TypeParam, 2, catenae::balanced>::multiplies() == 8
                          && catenae::iir_up3<TypeParam, 2, catenae::transparent>::multiplies() == 14
                          && catenae::iir_down3<TypeParam, 2, catenae::economy, 8>::multiplies() == 2,
                      "the designs' sizes at divisor 1: 6, 7, 8 and 14; 2 at economy's divisor 8");
        static_assert(thirdband<TypeParam, 2, 3, catenae::super_economy, 1, k_near>::multiplies() == 9
                          && thirdband<TypeParam, 2, 3, catenae::economy, 1, k_near>::multiplies() == 12
                          && thirdband<TypeParam, 2, 3, catenae::balanced, 1, k_near>::multiplies() == 15
                          && thirdband<TypeParam, 2, 3, catenae::transparent, 1, k_near>::multiplies() == 37
                          && thirdband<TypeParam, 2, 1, catenae::economy, 8, k_near>::multiplies() == 2,
                      "near-linear at divisor 1: 9, 12, 15 and 37; 2 at economy's divisor 8");
    }

    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TEST(iir_thirdband, ADecimatorsCountsFollowItsPhase) {
        using stage = catenae::iir_down3<double, 1>;
        const stage           s{};
        const auto            st = std::make_unique<stage::state>();
        catenae::no_workspace ws{};
        catenae::stage_traits<stage>::reset(s, *st);
        // From rest the first frame writes; then every third.
        const std::size_t want[7] = {1, 1, 1, 2, 2, 2, 3};
        for (std::size_t n = 1; n <= 7; ++n) {
            EXPECT_EQ(stage::outputs_for(*st, n), want[n - 1]) << n << " frames from rest";
            EXPECT_EQ(stage::outputs_from_rest(n), want[n - 1]) << n << " frames from rest";
        }
        EXPECT_EQ(stage::frames_needed(*st, 1), 1u);
        EXPECT_EQ(stage::frames_needed(*st, 2), 4u);
        // One frame in: two more are latched before the next writes.
        const double x[1] = {1.0};
        double       y[1] = {};
        EXPECT_EQ(s.run(*st, ws, catenae::span<const double>(x), catenae::span<double>(y)), 1u);
        EXPECT_EQ(stage::outputs_for(*st, 2), 0u);
        EXPECT_EQ(stage::outputs_for(*st, 3), 1u);
        EXPECT_EQ(stage::frames_needed(*st, 1), 3u);
        EXPECT_EQ(s.run(*st, ws, catenae::span<const double>(x), catenae::span<double>(y, 0)), 0u);
        EXPECT_EQ(stage::outputs_for(*st, 1), 0u);
        EXPECT_EQ(stage::outputs_for(*st, 2), 1u);
        EXPECT_EQ(stage::frames_needed(*st, 2), 5u);
    }

    // ---- The latency -------------------------------------------------------------------------

    /// The up3 impulse response's centroid, sum n h[n] / sum h[n]: the group delay at DC, in its
    /// output frames.
    template <typename Profile, std::uint32_t Divisor>
    void latency_is_the_dc_delay() {
        using up              = thirdband<double, 1, 3, Profile, Divisor>;
        using down            = thirdband<double, 1, 1, Profile, Divisor>;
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
        EXPECT_NEAR(sum, 3.0, 1e-9) << "the interpolator's gain of 3 at DC";
        EXPECT_NEAR(mom / sum, static_cast<double>(l.nominal), 1e-5) << "divisor " << Divisor;
        EXPECT_EQ(l.nominal, static_cast<float>(up::design::group_delay_dc));
        EXPECT_EQ(d.nominal, static_cast<float>(up::design::group_delay_dc / 3.0))
            << "a third, in a decimator's output frames";
        EXPECT_EQ(l.deviation, static_cast<float>(up::design::deviation_up));
        EXPECT_EQ(d.deviation, static_cast<float>(up::design::deviation_down));
        EXPECT_NEAR(static_cast<double>(d.deviation), static_cast<double>(l.deviation) / 3.0,
                    1e-6 * static_cast<double>(l.deviation))
            << "the same stray, in a decimator's output frames";
    }

    /// Near-linear: K frames down and 3K up, the design's deviation in high-rate frames, a third of
    /// it decimating; the impulse response's centroid, the delay at DC, is within it.
    template <typename Profile, std::uint32_t Divisor>
    void latency_is_path_zeros_delay() {
        using up              = thirdband<double, 1, 3, Profile, Divisor, k_near>;
        using down            = thirdband<double, 1, 1, Profile, Divisor, k_near>;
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
        EXPECT_NEAR(sum, 3.0, 1e-9) << "the interpolator's gain of 3 at DC";
        EXPECT_EQ(l.nominal, static_cast<float>(3 * up::design::delay));
        EXPECT_EQ(d.nominal, static_cast<float>(up::design::delay));
        EXPECT_EQ(l.deviation, static_cast<float>(up::design::delay_deviation));
        EXPECT_EQ(d.deviation, static_cast<float>(up::design::delay_deviation / 3.0));
        EXPECT_LE(std::fabs(mom / sum - static_cast<double>(l.nominal)), static_cast<double>(l.deviation) + 1e-9)
            << "divisor " << Divisor;
        for (std::size_t i = 0; i < 3 * up::design::delay; i += 3) {
            ASSERT_EQ(h[i], 0.0) << "path 0 is silent for K frames, at " << i;
        }
        EXPECT_EQ(h[3 * up::design::delay], 1.0) << "and then writes the impulse";
    }

    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TEST(iir_thirdband, ANearLinearLatencyIsPathZerosDelay) {
        latency_is_path_zeros_delay<catenae::super_economy, 1>();
        latency_is_path_zeros_delay<catenae::economy, 1>();
        latency_is_path_zeros_delay<catenae::balanced, 1>();
        latency_is_path_zeros_delay<catenae::transparent, 1>();
        latency_is_path_zeros_delay<catenae::transparent, 2>();
        latency_is_path_zeros_delay<catenae::economy, 4>();
        latency_is_path_zeros_delay<catenae::balanced, 8>();
    }

    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TEST(iir_thirdband, TheLatencyIsTheDelayAtDc) {
        latency_is_the_dc_delay<catenae::super_economy, 1>();
        latency_is_the_dc_delay<catenae::economy, 1>();
        latency_is_the_dc_delay<catenae::balanced, 1>();
        latency_is_the_dc_delay<catenae::transparent, 1>();
        latency_is_the_dc_delay<catenae::transparent, 2>();
        latency_is_the_dc_delay<catenae::economy, 4>();
        latency_is_the_dc_delay<catenae::balanced, 8>();
    }

    // ---- The tails ---------------------------------------------------------------------------

    /// Driven at full scale, then its tail of zeros: every joint, the latches and the rings are
    /// zero, and the next outputs silence; within the residue where the card states one.
    template <typename S, std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    void silent_after_the_tail() {
        using stage = thirdband<S, 2, Up, Profile, Divisor, Phase>;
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
        std::vector<v> y(stage::outputs_for(*st, 400) * 2);
        static_cast<void>(
            s.run(*st, ws, catenae::span<const v>(x.data(), x.size()), catenae::span<v>(y.data(), y.size())));
        // The tail a block at a time: a double recursion's runs to tens of thousands of frames,
        // more than a target's heap.
        constexpr std::size_t block = 768;
        const std::vector<v>  silence(block * 2, v{0});
        y.resize(3 * block * 2);
        for (std::size_t at = 0; at < stage::tail_frames(); at += block) {
            const std::size_t frames = std::min(block, stage::tail_frames() - at);
            const std::size_t made   = stage::outputs_for(*st, frames);
            static_cast<void>(s.run(*st, ws, catenae::span<const v>(silence.data(), frames * 2),
                                    catenae::span<v>(y.data(), made * 2)));
        }
        constexpr double residue = static_cast<double>(stage::flush_residue());
        for (const auto j : st->joints) {
            ASSERT_LE(std::fabs(static_cast<double>(j)), residue) << Up << " d" << Divisor;
        }
        if constexpr (Up == 1) {
            for (const v l : st->latch) {
                ASSERT_EQ(l, v{0}) << "d" << Divisor;
            }
        }
        for (const v r : st->ring) {
            ASSERT_EQ(r, v{0}) << "d" << Divisor;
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
        silent_after_the_tail<S, 3, Profile, 1, Phase>();
        silent_after_the_tail<S, 1, Profile, 1, Phase>();
        silent_after_the_tail<S, 3, Profile, 2, Phase>();
        silent_after_the_tail<S, 1, Profile, 4, Phase>();
        silent_after_the_tail<S, 3, Profile, 8, Phase>();
        silent_after_the_tail<S, 1, Profile, 8, Phase>();
    }

    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TYPED_TEST(iir_thirdband_formats, AfterItsTailTheStateIsZero) {
        using stage  = catenae::iir_up3<TypeParam, 1, catenae::transparent>;
        using near   = thirdband<TypeParam, 1, 3, catenae::transparent, 2, k_near>;
        using cycles = thirdband<TypeParam, 1, 3, catenae::transparent, 1, k_near>;
        if constexpr (catenae::format_traits<TypeParam>::is_fixed_point) {
            static_assert(stage::flush_residue() <= 0.0f && near::flush_residue() <= 0.0f
                              && cycles::flush_residue() <= 0.0f,
                          "no residue in fixed point");
        }
        else {
            constexpr bool flushed = CATENAE_FLUSH_TO_ZERO != 0 && catenae::detail::k_subnormal_control<TypeParam>;
            static_assert((stage::flush_residue() > 0.0f) == !flushed && (near::flush_residue() > 0.0f) == !flushed,
                          "a residue only where nothing flushes to zero");
            static_assert(cycles::flush_residue() > 0.0f, "but near-linear at transparent and divisor 1: its cycle");
        }
        profile_is_silent_after_its_tails<TypeParam, catenae::super_economy, iir_phase::nonlinear>();
        profile_is_silent_after_its_tails<TypeParam, catenae::economy, iir_phase::nonlinear>();
        profile_is_silent_after_its_tails<TypeParam, catenae::balanced, iir_phase::nonlinear>();
        profile_is_silent_after_its_tails<TypeParam, catenae::transparent, iir_phase::nonlinear>();
        profile_is_silent_after_its_tails<TypeParam, catenae::super_economy, k_near>();
        profile_is_silent_after_its_tails<TypeParam, catenae::economy, k_near>();
        profile_is_silent_after_its_tails<TypeParam, catenae::balanced, k_near>();
        profile_is_silent_after_its_tails<TypeParam, catenae::transparent, k_near>();
    }

    /// What a resonant full-scale drive may leave after the practical tail, in dB re full scale:
    /// measured at -114.82 (the nonlinear interpolator at transparent and divisor 1).
    constexpr double k_left_after_the_practical_tail_db = -114.0;

    /// In double, what is left of a path's resonant full-scale drive after the practical tail: the
    /// largest output of the 64 frames after it, in dB re full scale. A path's frame is an input
    /// frame going up and three going down, so the drive alternates at that rate.
    template <std::uint32_t Up, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    double left_after_the_practical_tail_db() {
        using stage                      = thirdband<double, 1, Up, Profile, Divisor, Phase>;
        constexpr std::size_t path_frame = Up == 3 ? 1 : 3;
        std::vector<double>   x(240);
        for (std::size_t n = 0; n < x.size(); ++n) {
            x[n] = (n / path_frame) % 2 == 0 ? 1.0 : -1.0;
        }
        x.resize(240 + stage::practical_tail_frames() + 64, 0.0);
        const std::vector<double> y    = run_stage<stage>(x, x.size());
        const std::size_t         from = stage::outputs_from_rest(240 + stage::practical_tail_frames());
        double                    left = 0.0;
        for (std::size_t i = from; i < y.size(); ++i) {
            left = std::max(left, std::fabs(y[i]));
        }
        return 20.0 * std::log10(std::max(left, 1e-300));
    }

    template <typename Profile, iir_phase Phase>
    double profile_left_after_the_practical_tail_db() {
        return std::max({left_after_the_practical_tail_db<3, Profile, 1, Phase>(),
                         left_after_the_practical_tail_db<1, Profile, 1, Phase>(),
                         left_after_the_practical_tail_db<3, Profile, 2, Phase>(),
                         left_after_the_practical_tail_db<1, Profile, 2, Phase>(),
                         left_after_the_practical_tail_db<3, Profile, 4, Phase>(),
                         left_after_the_practical_tail_db<1, Profile, 4, Phase>(),
                         left_after_the_practical_tail_db<3, Profile, 8, Phase>(),
                         left_after_the_practical_tail_db<1, Profile, 8, Phase>()});
    }

    // The practical tail is a count of decay, 120 dB through the largest pole radius (the card's
    // row), and not a level: a drive at a path's own resonance leaves the nonlinear interpolator up
    // to 5.2 dB more than that count removes. So what is left is held to the level measured, 114 dB
    // down, in both directions at every divisor; every near-linear design is 120 dB down.
    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TEST(iir_thirdband, AfterThePracticalTailAResonantDriveIsAtItsMeasuredLevel) {
        const double nonlinear[4] = {
            profile_left_after_the_practical_tail_db<catenae::super_economy, iir_phase::nonlinear>(),
            profile_left_after_the_practical_tail_db<catenae::economy, iir_phase::nonlinear>(),
            profile_left_after_the_practical_tail_db<catenae::balanced, iir_phase::nonlinear>(),
            profile_left_after_the_practical_tail_db<catenae::transparent, iir_phase::nonlinear>()};
        const double near_linear[4] = {profile_left_after_the_practical_tail_db<catenae::super_economy, k_near>(),
                                       profile_left_after_the_practical_tail_db<catenae::economy, k_near>(),
                                       profile_left_after_the_practical_tail_db<catenae::balanced, k_near>(),
                                       profile_left_after_the_practical_tail_db<catenae::transparent, k_near>()};
        std::printf("[ measured ] after the practical tail a resonant full-scale drive is left at %.2f, %.2f, %.2f and "
                    "%.2f dB (nonlinear) and at %.2f, %.2f, %.2f and %.2f dB (near-linear), the worst of both "
                    "directions and the four divisors at each profile\n",
                    nonlinear[0], nonlinear[1], nonlinear[2], nonlinear[3], near_linear[0], near_linear[1],
                    near_linear[2], near_linear[3]);
        for (std::size_t i = 0; i < 4; ++i) {
            EXPECT_LE(nonlinear[i], k_left_after_the_practical_tail_db) << i;
            EXPECT_LE(near_linear[i], -120.0) << i;
        }
    }

} // namespace
