/// @file test_iir_cascade.cpp
/// @brief The recursive cascades (include/catenae/iir_cascade.h): the chains they are, the stage
/// contract through one with a stage by 3, its latency, the near-linear round trip, and what
/// folds onto a passband frequency, each tone's and their sum.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/iir_cascade.h"
#include "catenae/iir_halfband.h"
#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "catenae_test/harness.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::iir_phase;

    template <iir_phase Phase>
    constexpr const char* phase_name = Phase == iir_phase::nonlinear ? "nonlinear" : "near-linear";

    template <typename S>
    class iir_cascade_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(iir_cascade_formats, formats, );

    // ---- The chains ----------------------------------------------------------------------------

    /// Every factor's cascade in both directions is the chain the card writes: the half-bands at
    /// the divisors from the cascade's lower rate up, and the stage by 3 at the high-rate end.
    template <typename S, std::size_t Ch, typename P, iir_phase Ph>
    struct cards {
        template <std::uint32_t D>
        using d2 = catenae::iir_down2<S, Ch, P, D, Ph>;
        template <std::uint32_t D>
        using u2 = catenae::iir_up2<S, Ch, P, D, Ph>;
        template <std::uint32_t D>
        using d3 = catenae::iir_down3<S, Ch, P, D, Ph>;
        template <std::uint32_t D>
        using u3 = catenae::iir_up3<S, Ch, P, D, Ph>;
        template <std::size_t Factor>
        using down = catenae::iir_down_by<S, Ch, Factor, P, Ph>;
        template <std::size_t Factor>
        using up = catenae::iir_up_by<S, Ch, Factor, P, Ph>;
        template <typename... St>
        using chain = catenae::chain<St...>;

        static constexpr bool halves() {
            static_assert(std::is_same<down<2>, chain<d2<1>>>::value, "down by 2");
            static_assert(std::is_same<down<4>, chain<d2<2>, d2<1>>>::value, "down by 4");
            static_assert(std::is_same<down<8>, chain<d2<4>, d2<2>, d2<1>>>::value, "down by 8");
            static_assert(std::is_same<down<16>, chain<d2<8>, d2<4>, d2<2>, d2<1>>>::value, "down by 16");
            static_assert(std::is_same<up<2>, chain<u2<1>>>::value, "up by 2");
            static_assert(std::is_same<up<4>, chain<u2<1>, u2<2>>>::value, "up by 4");
            static_assert(std::is_same<up<8>, chain<u2<1>, u2<2>, u2<4>>>::value, "up by 8");
            static_assert(std::is_same<up<16>, chain<u2<1>, u2<2>, u2<4>, u2<8>>>::value, "up by 16");
            return true;
        }

        static constexpr bool thirds() {
            static_assert(std::is_same<down<3>, chain<d3<1>>>::value, "down by 3");
            static_assert(std::is_same<down<6>, chain<d3<2>, d2<1>>>::value, "down by 6");
            static_assert(std::is_same<down<12>, chain<d3<4>, d2<2>, d2<1>>>::value, "down by 12");
            static_assert(std::is_same<down<24>, chain<d3<8>, d2<4>, d2<2>, d2<1>>>::value, "down by 24");
            static_assert(std::is_same<up<3>, chain<u3<1>>>::value, "up by 3");
            static_assert(std::is_same<up<6>, chain<u2<1>, u3<2>>>::value, "up by 6");
            static_assert(std::is_same<up<12>, chain<u2<1>, u2<2>, u3<4>>>::value, "up by 12");
            static_assert(std::is_same<up<24>, chain<u2<1>, u2<2>, u2<4>, u3<8>>>::value, "up by 24");
            return true;
        }

        template <std::size_t Factor>
        static constexpr bool rates() {
            constexpr auto f = static_cast<std::uint32_t>(Factor);
            static_assert(down<Factor>::rate_ratio.up == 1 && down<Factor>::rate_ratio.down == f, "down by the factor");
            static_assert(up<Factor>::rate_ratio.up == f && up<Factor>::rate_ratio.down == 1, "up by the factor");
            static_assert(down<Factor>::input_group == Factor && up<Factor>::output_quantum == Factor,
                          "a group of the factor in, or a quantum of it out");
            return true;
        }
    };

    // @relation(CAT-IIR-CASCADE-001, scope=function)
    TEST(iir_cascade, EachCascadeIsTheChainItsCardWrites) {
        using a = cards<float, 2, catenae::economy, iir_phase::nonlinear>;
        using b = cards<catenae::q15, 1, catenae::transparent, iir_phase::near_linear>;
        using c = cards<double, 1, catenae::super_economy, iir_phase::near_linear>;
        static_assert(a::halves() && b::halves() && c::halves(), "the half-bands' cascades are the types they were");
        static_assert(a::thirds() && b::thirds() && c::thirds(), "the stage by 3 at the high-rate end");
        static_assert(a::rates<3>() && a::rates<6>() && a::rates<12>() && a::rates<24>(), "by 3, 6, 12 and 24");
        static_assert(b::rates<2>() && b::rates<4>() && b::rates<8>() && b::rates<16>(), "by 2, 4, 8 and 16");
        static_assert(std::is_same<catenae::iir_down_by<float, 2, 6>, a::down<6>>::value
                          && std::is_same<catenae::iir_up_by<float, 2, 6>, a::up<6>>::value,
                      "economy and nonlinear where neither is named");
        SUCCEED();
    }

    // ---- The stage contract --------------------------------------------------------------------

    template <typename Stage>
    void the_generic_tests_pass() {
        const Stage stage{};
        EXPECT_TRUE(catenae_test::reset_ignores_storage(stage));
        EXPECT_TRUE(catenae_test::counts_are_exact(stage));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(stage, true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(stage));
    }

    // @relation(CAT-IIR-CASCADE-003, scope=function)
    TYPED_TEST(iir_cascade_formats, ItKeepsTheStageContract) {
        using s  = TypeParam;
        using nl = iir_phase;
        the_generic_tests_pass<catenae::iir_down_by<s, 2, 3>>();
        the_generic_tests_pass<catenae::iir_up_by<s, 1, 3, catenae::transparent, nl::near_linear>>();
        the_generic_tests_pass<catenae::iir_down_by<s, 2, 6>>();
        the_generic_tests_pass<catenae::iir_up_by<s, 1, 6, catenae::transparent, nl::near_linear>>();
        the_generic_tests_pass<catenae::iir_down_by<s, 1, 12, catenae::balanced, nl::near_linear>>();
        the_generic_tests_pass<catenae::iir_up_by<s, 2, 12, catenae::super_economy>>();
        the_generic_tests_pass<catenae::iir_down_by<s, 1, 24, catenae::transparent>>();
        the_generic_tests_pass<catenae::iir_up_by<s, 1, 24, catenae::economy, nl::near_linear>>();
    }

    // ---- The response --------------------------------------------------------------------------

    template <typename Profile, std::size_t Factor, iir_phase Phase>
    using down_by = catenae::iir_down_by<double, 1, Factor, Profile, Phase>;

    template <typename Profile, std::size_t Factor, iir_phase Phase>
    using up_by = catenae::iir_up_by<double, 1, Factor, Profile, Phase>;

    /// The filter a cascade is at its higher rate, from its own output: its impulse response over
    /// `frames` frames of the lower rate. An interpolator's is what one frame writes, its gain of
    /// Factor taken out. A decimator's output k is that filter's at Factor k, so an impulse at
    /// input j writes its response at Factor k - j: Factor runs, interleaved.
    template <typename Profile, std::size_t Factor, iir_phase Phase, bool Up>
    std::vector<double> response(std::size_t frames) {
        if constexpr (Up) {
            std::vector<double> h = m::impulse_response<up_by<Profile, Factor, Phase>>(frames);
            for (double& v : h) {
                v /= static_cast<double>(Factor);
            }
            return h;
        }
        else {
            std::vector<double> h(frames * Factor, 0.0);
            for (std::size_t j = 0; j < Factor; ++j) {
                m::instance<down_by<Profile, Factor, Phase>> c;
                std::vector<double>                          x((frames + 1) * Factor, 0.0);
                x[j]                        = 1.0;
                const std::vector<double> y = c.run(x);
                for (std::size_t k = j == 0 ? 0 : 1; k < y.size() && Factor * k - j < h.size(); ++k) {
                    h[Factor * k - j] = y[k];
                }
            }
            return h;
        }
    }

    /// Frames of the lower rate that hold a cascade's response to about 240 dB: twice its practical
    /// tail, after which any drive within full scale leaves 120 dB below, and its latency.
    template <typename Profile, std::size_t Factor, iir_phase Phase, bool Up>
    std::size_t response_frames() {
        const up_by<Profile, Factor, Phase>   u{};
        const down_by<Profile, Factor, Phase> d{};
        const std::size_t tail = Up ? u.practical_tail_frames() : d.practical_tail_frames() / Factor;
        const double      latency =
            static_cast<double>(Up ? u.latency().nominal / static_cast<float>(Factor) : d.latency().nominal);
        return 2 * tail + static_cast<std::size_t>(latency) + 64;
    }

    // ---- Latency -------------------------------------------------------------------------------

    /// A chain's latency from its stages' own, each carried to the output rate.
    template <typename... St>
    catenae::stage_latency summed(const catenae::chain<St...>& /*chain*/) {
        double     nominal   = 0.0;
        double     deviation = 0.0;
        const auto add       = [&](catenae::stage_latency l, catenae::ratio r) {
            const double scale = static_cast<double>(r.up) / static_cast<double>(r.down);
            nominal            = nominal * scale + static_cast<double>(l.nominal);
            deviation          = deviation * scale + static_cast<double>(l.deviation);
        };
        (add(St{}.latency(), catenae::stage_traits<St>::rate_ratio), ...);
        return {static_cast<float>(nominal), static_cast<float>(deviation)};
    }

    /// The cascade's latency is its stages' summed; and it is its response's delay: at DC the
    /// nominal one where no stage is near-linear, and over the passband within the deviation.
    template <typename Profile, std::size_t Factor, iir_phase Phase, bool Up>
    void latency_is_the_stages_summed() {
        using cascade = std::conditional_t<Up, up_by<Profile, Factor, Phase>, down_by<Profile, Factor, Phase>>;
        const cascade                c{};
        const catenae::stage_latency l         = c.latency();
        const catenae::stage_latency want      = summed(c);
        const auto                   nominal   = static_cast<double>(l.nominal);
        const auto                   deviation = static_cast<double>(l.deviation);
        EXPECT_NEAR(nominal, static_cast<double>(want.nominal), 1e-5 * nominal) << Factor;
        EXPECT_NEAR(deviation, static_cast<double>(want.deviation), 1e-5 * nominal) << Factor;
        // The response is at the higher rate; the latency is in output frames.
        const double              rate = Up ? 1.0 : static_cast<double>(Factor);
        const std::vector<double> h =
            response<Profile, Factor, Phase, Up>(response_frames<Profile, Factor, Phase, Up>());
        const double edge  = m::passband_of<Profile> / static_cast<double>(Factor);
        const double slack = 1e-4 * nominal;
        if (Phase == iir_phase::nonlinear) {
            EXPECT_NEAR(m::group_delay(h, 0.0) / rate, nominal, slack) << phase_name<Phase> << " by " << Factor;
        }
        for (const double t : {0.0, 0.3, 0.6, 0.9, 1.0}) {
            const double delay = m::group_delay(h, t * edge) / rate;
            if (Phase == iir_phase::nonlinear) {
                EXPECT_GE(delay, nominal - slack) << phase_name<Phase> << " by " << Factor << " at " << t;
                EXPECT_LE(delay, nominal + deviation + slack) << phase_name<Phase> << " by " << Factor << " at " << t;
            }
            else {
                EXPECT_NEAR(delay, nominal, deviation + slack) << phase_name<Phase> << " by " << Factor << " at " << t;
            }
        }
    }

    template <typename Profile, iir_phase Phase>
    void latencies_are_the_stages_summed() {
        latency_is_the_stages_summed<Profile, 3, Phase, false>();
        latency_is_the_stages_summed<Profile, 6, Phase, true>();
#if !defined(CATENAE_TEST_EMULATED)
        latency_is_the_stages_summed<Profile, 3, Phase, true>();
        latency_is_the_stages_summed<Profile, 6, Phase, false>();
        latency_is_the_stages_summed<Profile, 12, Phase, false>();
        latency_is_the_stages_summed<Profile, 12, Phase, true>();
        latency_is_the_stages_summed<Profile, 24, Phase, false>();
        latency_is_the_stages_summed<Profile, 24, Phase, true>();
#endif
    }

    // Down by 12 at economy: the stage by 3 at divisor 4 delays its own frames, a quarter of that
    // in the cascade's, and the half-band at divisor 2 a half.
    // @relation(CAT-IIR-CASCADE-003, scope=function)
    TEST(iir_cascade, TheLatencyIsItsStagesSummed) {
        const double by3 = static_cast<double>(catenae::iir_down3<double, 1, catenae::economy, 4>{}.latency().nominal);
        const double at2 = static_cast<double>(catenae::iir_down2<double, 1, catenae::economy, 2>{}.latency().nominal);
        const double at1 = static_cast<double>(catenae::iir_down2<double, 1, catenae::economy, 1>{}.latency().nominal);
        const catenae::iir_down_by<double, 1, 12> down{};
        EXPECT_NEAR(static_cast<double>(down.latency().nominal), by3 / 4.0 + at2 / 2.0 + at1, 1e-5);
        latencies_are_the_stages_summed<catenae::economy, iir_phase::nonlinear>();
        latencies_are_the_stages_summed<catenae::economy, iir_phase::near_linear>();
        latencies_are_the_stages_summed<catenae::transparent, iir_phase::nonlinear>();
        latencies_are_the_stages_summed<catenae::transparent, iir_phase::near_linear>();
    }

    // ---- The near-linear round trip ------------------------------------------------------------

    constexpr iir_phase k_near = iir_phase::near_linear;

    /// The round trip's delay in full-rate frames, from the cascades' latencies: the delay paths
    /// composed, a whole number.
    template <typename Profile, std::size_t Factor>
    std::size_t round_trip_delay() {
        const double factor = static_cast<double>(Factor);
        const double t      = factor * static_cast<double>(down_by<Profile, Factor, k_near>{}.latency().nominal)
                         + static_cast<double>(up_by<Profile, Factor, k_near>{}.latency().nominal);
        EXPECT_EQ(t, std::floor(t)) << "the delay paths compose to whole full-rate frames, by " << Factor;
        return static_cast<std::size_t>(t);
    }

    /// What is left at f (cycles per full-rate frame) of a tone removed by its round trip down and
    /// up by Factor: the tone delayed by the composed latency plus `off`, minus the round trip, in
    /// dB re the tone.
    template <typename Profile, std::size_t Factor>
    double round_trip_residual_db(double f, std::size_t off = 0) {
        const std::size_t                             n = 512 * Factor + 4096;
        const std::vector<double>                     x = m::sine<double>(n, f, 0.5);
        m::instance<down_by<Profile, Factor, k_near>> dn;
        m::instance<up_by<Profile, Factor, k_near>>   up_again;
        const std::vector<double>                     back = up_again.run(dn.run(x));
        const std::size_t                             t    = round_trip_delay<Profile, Factor>() + off;
        const std::size_t                             skip = 256 * Factor + t;
        std::vector<double>                           r;
        for (std::size_t i = skip; i < back.size(); ++i) {
            r.push_back(x[i - t] - back[i]);
        }
        return m::tone_db(r, 0, f, 0.5);
    }

    /// The worst of the passband's tones, through the cascades by 3, 6, 12 and 24, and where in the
    /// passband each is, as a fraction of its edge.
    struct round_trips {
        double by[4] = {-400.0, -400.0, -400.0, -400.0};
        double at[4] = {0.0, 0.0, 0.0, 0.0};

        double worst() const {
            return std::max({by[0], by[1], by[2], by[3]});
        }

        void take(std::size_t i, double db, double t) {
            if (db > by[i]) {
                by[i] = db;
                at[i] = t;
            }
        }
    };

    /// Over a grid of tones to the passband's edge, the edge among them: 200 on a host, where a
    /// residual's nulls and crests are a few hundredths of the passband apart, and four under an
    /// emulator.
    template <typename Profile>
    round_trips worst_round_trips() {
        round_trips worst;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t tones = 4;
#else
        constexpr std::size_t tones = 200;
#endif
        for (std::size_t i = 1; i <= tones; ++i) {
            const double t = static_cast<double>(i) / static_cast<double>(tones);
            const double f = t * m::passband_of<Profile>;
            worst.take(0, round_trip_residual_db<Profile, 3>(f / 3.0), t);
            worst.take(1, round_trip_residual_db<Profile, 6>(f / 6.0), t);
            worst.take(2, round_trip_residual_db<Profile, 12>(f / 12.0), t);
            worst.take(3, round_trip_residual_db<Profile, 24>(f / 24.0), t);
        }
        std::printf("[ measured ] %s: the near-linear round trip leaves a removed tone %.2f, %.2f, %.2f and %.2f dB "
                    "down at worst, by 3, 6, 12 and 24, at %.3f, %.3f, %.3f and %.3f of the passband's edge\n",
                    m::profile_name<Profile>, worst.by[0], worst.by[1], worst.by[2], worst.by[3], worst.at[0],
                    worst.at[1], worst.at[2], worst.at[3]);
        return worst;
    }

    // Through the near-linear cascades by 3, 6, 12 and 24, removing a tone of the usable band (up
    // to p of the low rate, the edge included) leaves it -55 dB down at the 70 dB profiles and
    // -106 dB at transparent: what the designs' delay deviations leave, each the cheapest that holds
    // A + 1 dB (D57). The worst are at the edge: -55.69 at super_economy by 12 and -106.67 at
    // transparent by 24. Over the same grid the half-bands' own cascades measure -60.98 and -107.10,
    // within the -60 and -100 that tests/test_iir_quality.cpp holds them to. One frame off, nothing
    // cancels.
    // @relation(CAT-IIR-CASCADE-003, CAT-IIR-CASCADE-005, scope=function)
    TEST(iir_cascade, ANearLinearRoundTripCancelsToItsDesignsDeviation) {
        const round_trips se = worst_round_trips<catenae::super_economy>();
        const round_trips ec = worst_round_trips<catenae::economy>();
        const round_trips ba = worst_round_trips<catenae::balanced>();
        const round_trips tr = worst_round_trips<catenae::transparent>();
        EXPECT_LE(se.worst(), -55.0);
        EXPECT_LE(ec.worst(), -55.0);
        EXPECT_LE(ba.worst(), -55.0);
        EXPECT_LE(tr.worst(), -106.0);
        const double f = 0.5 * m::passband_of<catenae::economy> / 6.0;
        EXPECT_GE((round_trip_residual_db<catenae::economy, 6>(f, 1)), -40.0) << "T + 1 does not cancel";
    }

    // ---- What folds onto the passband ----------------------------------------------------------

    /// At a passband frequency f0 of the lower rate, the Factor - 1 tones of the higher rate that
    /// fold onto it going down, or its Factor - 1 images going up, re the tone: the largest, and
    /// their power sum, in dB, the worst over the passband.
    struct folds {
        double each = -400.0;
        double sum  = -400.0;
    };

    template <typename Profile, std::size_t Factor, iir_phase Phase, bool Up>
    folds folds_of() {
        const std::vector<double> h =
            response<Profile, Factor, Phase, Up>(response_frames<Profile, Factor, Phase, Up>());
        const double          factor = static_cast<double>(Factor);
        folds                 worst;
        constexpr std::size_t points = 16;
        for (std::size_t i = 1; i <= points; ++i) {
            const double f0    = m::passband_of<Profile> * static_cast<double>(i) / static_cast<double>(points);
            double       power = 0.0;
            for (std::size_t k = 1; k < Factor; ++k) {
                const double g = std::abs(m::dtft(h, (f0 + static_cast<double>(k)) / factor));
                worst.each     = std::max(worst.each, m::db(g));
                power += g * g;
            }
            worst.sum = std::max(worst.sum, 10.0 * std::log10(power));
        }
        return worst;
    }

    /// What the folds' power sum may stand above -A, in dB: 7 for five equal folds, and 3.2 as
    /// measured (-66.89 dB at worst, near-linear super_economy by 12).
    constexpr double k_sum = 3.2;

    /// One profile in one variant: every fold A down, and their sum within the card's distance of A.
    template <typename Profile, iir_phase Phase>
    void folds_are_a_down() {
        const double a = static_cast<double>(Profile::attenuation_db);
        folds        down[3];
        folds        up[3];
        down[0] = folds_of<Profile, 6, Phase, false>();
        up[0]   = folds_of<Profile, 6, Phase, true>();
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t measured = 1; // under an emulator, by 6 alone
#else
        constexpr std::size_t measured = 3;
        down[1]                        = folds_of<Profile, 12, Phase, false>();
        up[1]                          = folds_of<Profile, 12, Phase, true>();
        down[2]                        = folds_of<Profile, 24, Phase, false>();
        up[2]                          = folds_of<Profile, 24, Phase, true>();
        std::printf("[ measured ] %s %s: the largest fold and the folds' power sum, down by 6, 12 and 24: %.2f and "
                    "%.2f, %.2f and %.2f, %.2f and %.2f dB; up: %.2f and %.2f, %.2f and %.2f, %.2f and %.2f dB\n",
                    phase_name<Phase>, m::profile_name<Profile>, down[0].each, down[0].sum, down[1].each, down[1].sum,
                    down[2].each, down[2].sum, up[0].each, up[0].sum, up[1].each, up[1].sum, up[2].each, up[2].sum);
#endif
        for (std::size_t i = 0; i < measured; ++i) {
            EXPECT_LE(down[i].each, -a) << phase_name<Phase> << " " << m::profile_name<Profile> << " down " << i;
            EXPECT_LE(up[i].each, -a) << phase_name<Phase> << " " << m::profile_name<Profile> << " up " << i;
            EXPECT_LE(down[i].sum, -a + k_sum) << phase_name<Phase> << " " << m::profile_name<Profile> << " down " << i;
            EXPECT_LE(up[i].sum, -a + k_sum) << phase_name<Phase> << " " << m::profile_name<Profile> << " up " << i;
        }
    }

    // The card's limit: each stage holds A on its own folds, a half-band's one and the stage by 3's
    // two, so a passband frequency takes up to five by 24, each A down and together not. Read from
    // the cascade's own response at 16 passband frequencies to the edge.
    // @relation(CAT-IIR-CASCADE-004, CAT-IIR-CASCADE-006, scope=function)
    TEST(iir_cascade, EachFoldIsADownAndTheirSumTheCards) {
        folds_are_a_down<catenae::super_economy, iir_phase::nonlinear>();
        folds_are_a_down<catenae::economy, iir_phase::nonlinear>();
        folds_are_a_down<catenae::balanced, iir_phase::nonlinear>();
        folds_are_a_down<catenae::transparent, iir_phase::nonlinear>();
        folds_are_a_down<catenae::super_economy, iir_phase::near_linear>();
        folds_are_a_down<catenae::economy, iir_phase::near_linear>();
        folds_are_a_down<catenae::balanced, iir_phase::near_linear>();
        folds_are_a_down<catenae::transparent, iir_phase::near_linear>();
    }

} // namespace
