/// @file test_guard_band_quality.cpp
/// @brief The guard band filter's quality, measured on its own output
/// (include/catenae/guard_band.h): each form's stopband, passband and zero at Nyquist, the
/// aliases a decimating chain leaves with and without it, the order each half-band needs, the
/// group delay, and the fixed formats' floors and quantized taps.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_guard_band.cpp at 4496888, as tests of
// catenae's filter through the chain's entry: the bounds and the pinned numbers are
// SampleRateTap's, the numbers printed are catenae's own.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/guard_band.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "catenae/resample.h"
#include "catenae/sample_traits.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::guard_phase;
    using catenae::half_band_kind;
    using catenae::iir_phase;

#if defined(CATENAE_TEST_EMULATED)
    constexpr int         k_grid        = 64;  // under an emulator in software double: a coarser scan,
    constexpr int         k_rule_points = 100; // a coarser guard band,
    constexpr std::size_t k_span        = 512; // a shorter fit
    constexpr int         k_guard_tones = 4;   // and four tones across the guard band
    constexpr int         k_tap_points  = 512;
#else
    constexpr int         k_grid        = 2048;
    constexpr int         k_rule_points = 1000;
    constexpr std::size_t k_span        = 2048;
    constexpr int         k_guard_tones = 16;
    constexpr int         k_tap_points  = 16384;
#endif

    template <typename S>
    class guard_band_quality_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double, catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(guard_band_quality_formats, formats, );

    template <typename S>
    class guard_band_quality_fixed_formats : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(guard_band_quality_fixed_formats, fixed_formats, );

    template <typename S>
    constexpr const char* k_format =
        std::is_same<S, catenae::q15>::value
            ? "Q15"
            : (std::is_same<S, catenae::q31>::value
                   ? "Q31"
                   : (std::is_same<S, catenae::q4_27>::value ? "Q4.27"
                                                             : (std::is_same<S, float>::value ? "float" : "double")));

    /// A double filter's impulse response: a Chebyshev II's over three practical tails, so what
    /// is cut is below double's rounding; an FIR's whole.
    template <typename Filter>
    std::vector<double> response() {
        return m::impulse_response<catenae::chain<Filter>>(3 * Filter::practical_tail_frames() + 64);
    }

    // ---- The spec ------------------------------------------------------------------------------

    /// The worst stopband from the stop edge, the passband's extremes to p and the response at
    /// Nyquist of a sequence, on the grid over each band.
    struct band_measure {
        double stopband_db = 0.0;
        double pass_max_db = -400.0;
        double pass_min_db = 400.0;
        double nyquist_db  = 0.0;
    };

    band_measure measure_bands(const std::vector<double>& h, double p, double stop_edge) {
        band_measure r;
        double       worst = 0.0;
        for (int g = 0; g <= k_grid; ++g) {
            const double t = static_cast<double>(g) / static_cast<double>(k_grid);
            worst          = std::max(worst, std::abs(m::dtft(h, stop_edge + (0.5 - stop_edge) * t)));
            const double v = m::db(std::abs(m::dtft(h, p * t)));
            r.pass_max_db  = std::max(r.pass_max_db, v);
            r.pass_min_db  = std::min(r.pass_min_db, v);
        }
        r.stopband_db = m::db(worst);
        r.nyquist_db  = m::db(std::abs(m::dtft(h, 0.5)));
        return r;
    }

#if !defined(CATENAE_TEST_EMULATED)
    /// Where a response first reaches -a dB going up from p, on 4096 points to 1/2.
    double first_at(const std::vector<double>& h, double p, double a) {
        for (int g = 0; g <= 4096; ++g) {
            const double f = p + (0.5 - p) * static_cast<double>(g) / 4096.0;
            if (m::db(std::abs(m::dtft(h, f))) <= -a) {
                return f;
            }
        }
        return 0.5;
    }
#endif

    // SampleRateTap's guard_band.EachFormMeetsItsSpec: from the shipping double filter's impulse
    // response at every setting, the stopband from the stated edge at -A dB or below, the passband
    // within 0.01 dB to p (the Chebyshev II monotone from 0 dB down to -0.01 dB at p, the FIR 0.01
    // dB peak to peak), and the zero at Nyquist.
    // @relation(CAT-GUARD-BAND-006, scope=function)
    TEST(guard_band_quality, EachFormMeetsItsSpec) {
        m::for_each_guard_setting([](auto s) {
            using setting           = decltype(s);
            using chebyshev         = typename setting::template filter<double, guard_phase::nonlinear>;
            using fir               = typename setting::template filter<double, guard_phase::linear>;
            const double       a    = setting::attenuation_db;
            const double       p    = setting::passband;
            const auto         hn   = response<chebyshev>();
            const band_measure mn   = measure_bands(hn, p, chebyshev::design::stop_edge);
            const band_measure ml   = measure_bands(response<fir>(), p, fir::design::stop_edge);
            const unsigned     taps = m::printable(fir::table().size());
            std::printf("[ measured ] %s, order %u: Chebyshev II stopband %.3f dB from %.4f, passband %.5f .. %.5f dB, "
                        "Nyquist %.0f dB; type II FIR (N = %u) stopband %.2f dB, passband %.5f dB peak to peak, "
                        "Nyquist %.0f dB\n",
                        setting::name, setting::order, mn.stopband_db, chebyshev::design::stop_edge, mn.pass_min_db,
                        mn.pass_max_db, mn.nyquist_db, taps, ml.stopband_db, ml.pass_max_db - ml.pass_min_db,
                        ml.nyquist_db);
            EXPECT_LE(mn.stopband_db, -a + 1e-3) << "equiripple at -A from the stop edge, " << setting::name;
            EXPECT_LE(mn.pass_max_db, 1e-9) << setting::name;
            EXPECT_GE(mn.pass_min_db, -0.01 - 1e-6) << setting::name;
            EXPECT_LE(mn.nyquist_db, -200.0) << setting::name;
            EXPECT_LE(ml.stopband_db, -a) << setting::name;
            EXPECT_LE(ml.pass_max_db - ml.pass_min_db, 0.01) << setting::name;
            EXPECT_LE(ml.nyquist_db, -200.0) << setting::name;
            EXPECT_NEAR(chebyshev::design::stop_edge, fir::design::stop_edge, 1e-15)
                << "both forms reach A from the Chebyshev's stop edge";
#if !defined(CATENAE_TEST_EMULATED)
            // The stop edge is where the Chebyshev II first reaches A: the scan finds it there.
            EXPECT_NEAR(first_at(hn, p, a - 1e-3), chebyshev::design::stop_edge, (0.5 - p) / 4096.0) << setting::name;
#endif
        });
    }

    template <typename T>
    bool is_zero(T v) {
        return !(v < T{}) && !(v > T{});
    }

    /// A 0.9 full-scale tone at Nyquist through a filter: the largest magnitude left in the second
    /// half of 4000 frames, of full scale.
    template <typename Filter>
    double nyquist_residue() {
        using v = typename Filter::input_port::value_type;
        std::vector<v> x(4000);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = m::from_unit<v>(i % 2 == 0 ? 0.9 : -0.9);
        }
        m::instance<catenae::chain<Filter>> c;
        const std::vector<v>                y     = c.run(x);
        double                              worst = 0.0;
        for (std::size_t i = 2000; i < y.size(); ++i) {
            worst = std::max(worst, std::fabs(m::to_unit(y[i])));
        }
        return worst;
    }

    // SampleRateTap's guard_band_test.TheZeroAtNyquistIsExactInEveryFormat. In the table: the
    // Chebyshev's first-order section's numerator is b0 (1 + z^-1) in every format, b0 == b1 bit
    // for bit, and it is the first section; the FIR's taps are symmetric, so their alternating sum
    // is exactly zero. Through the filter: a 0.9 full-scale Nyquist tone leaves an exact zero in
    // fixed point and a floating residue at the format's rounding.
    // @relation(CAT-GUARD-BAND-006, scope=function)
    TYPED_TEST(guard_band_quality_formats, TheZeroAtNyquistIsExactInEveryFormat) {
        m::for_each_guard_setting([](auto s) {
            using setting           = decltype(s);
            using chebyshev         = typename setting::template filter<TypeParam, guard_phase::nonlinear>;
            using fir               = typename setting::template filter<TypeParam, guard_phase::linear>;
            using v                 = catenae::storage_t<TypeParam>;
            int         first_order = 0;
            const auto& rows        = chebyshev::table();
            for (std::size_t i = 0; i < rows.size(); ++i) {
                if (is_zero(rows[i][2]) && is_zero(rows[i][4])) {
                    ++first_order;
                    EXPECT_EQ(rows[i][0], rows[i][1]) << "b0 == b1: the zero at z = -1";
                    EXPECT_EQ(i, 0u) << "the first-order section has the smallest pole radius";
                }
            }
            EXPECT_EQ(first_order, 1) << setting::name;
            // A mirrored pair at a time: tap k and tap N - 1 - k enter the alternating sum with
            // opposite signs (N - 1 is odd), so each pair is exactly zero when the taps are equal.
            const auto& q           = fir::table();
            double      alternating = 0.0;
            for (std::size_t k = 0; k < q.size() / 2; ++k) {
                const double pair = static_cast<double>(q[k]) - static_cast<double>(q[q.size() - 1 - k]);
                alternating += (k % 2 == 0 ? 1.0 : -1.0) * pair;
            }
            EXPECT_EQ(alternating, 0.0) << setting::name;
            const double wn = nyquist_residue<chebyshev>();
            const double wl = nyquist_residue<fir>();
            if constexpr (std::is_floating_point<v>::value) {
                const double tol = std::is_same<v, float>::value ? 1e-6 : 1e-14;
                EXPECT_LE(wn, tol) << setting::name;
                EXPECT_LE(wl, tol) << setting::name;
            }
            else {
                EXPECT_EQ(wn, 0.0) << setting::name;
                EXPECT_EQ(wl, 0.0) << setting::name;
            }
        });
    }

    // ---- The order each half-band needs --------------------------------------------------------

    /// A half-band's response at divisor 1, from the shipping interpolator (its gain of 2 taken
    /// out): the FIR, the nonlinear or the near-linear recursive one.
    template <typename Profile, half_band_kind Kind>
    std::vector<double> half_band_response() {
        std::vector<double> h;
        if constexpr (Kind == half_band_kind::fir) {
            h = m::impulse_response<catenae::chain<catenae::up2<double, 1, Profile>>>(512);
        }
        else {
            constexpr iir_phase phase =
                Kind == half_band_kind::nonlinear ? iir_phase::nonlinear : iir_phase::near_linear;
            using stage = catenae::iir_up2<double, 1, Profile, 1, phase>;
            h           = m::impulse_response<catenae::chain<stage>>(3 * stage::practical_tail_frames() + 32);
        }
        for (double& v : h) {
            v *= 0.5;
        }
        return h;
    }

    /// The worst product of what a half-band aliases onto f in [p, 1/2] of the low rate and the
    /// Chebyshev II there, in dB: SampleRateTap's rule for the order. The half-band is `Behind`'s,
    /// the filter the one whose order `Order` names.
    template <typename Profile, half_band_kind Behind, half_band_kind Order>
    double worst_guard_band_alias() {
        using filter                    = catenae::guard_band<double, 1, Order, Profile, guard_phase::nonlinear>;
        const std::vector<double> hb    = half_band_response<Profile, Behind>();
        const std::vector<double> g     = response<filter>();
        const double              p     = m::passband_of<Profile>;
        double                    worst = 0.0;
        for (int k = 0; k <= k_rule_points; ++k) {
            const double f_low = p + (0.5 - p) * static_cast<double>(k) / static_cast<double>(k_rule_points);
            worst = std::max(worst, std::abs(m::dtft(hb, 0.5 - f_low / 2.0)) * std::abs(m::dtft(g, f_low)));
        }
        return m::db(worst);
    }

    /// Behind each kind at a profile: the worst guard band alias at the kind's own order.
    template <typename Profile>
    std::array<double, 3> at_the_named_orders() {
        using k = half_band_kind;
        return {{worst_guard_band_alias<Profile, k::nonlinear, k::nonlinear>(),
                 worst_guard_band_alias<Profile, k::near_linear, k::near_linear>(),
                 worst_guard_band_alias<Profile, k::fir, k::fir>()}};
    }

    // SampleRateTap's guard_band.OrderIsTheLowestOddOrderWhoseGuardBandAliasIsAtHalfA, at the
    // orders catenae carries: behind each half-band the worst alias in the guard band is at or
    // below -A/2 at the order the card names, pinned as SampleRateTap measured it; and where the
    // card names two orders for a profile, the lower one does not hold the rule behind the
    // near-linear and the FIR half-band. (SampleRateTap also tries orders 3 to 11 at every profile,
    // through DspTap's designer; catenae carries the six designs.)
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(guard_band_quality, EachOrderLeavesTheGuardBandsAliasesAtHalfA) {
        using k                                          = half_band_kind;
        const std::array<std::array<double, 3>, 4> worst = {
            {at_the_named_orders<catenae::super_economy>(), at_the_named_orders<catenae::economy>(),
             at_the_named_orders<catenae::balanced>(), at_the_named_orders<catenae::transparent>()}};
        // SampleRateTap's k_at_named: behind the nonlinear, the near-linear and the FIR half-band.
        constexpr std::array<std::array<double, 3>, 4> pinned = {{{{-40.11, -39.56, -40.88}},
                                                                  {{-43.47, -39.17, -36.96}},
                                                                  {{-40.23, -37.77, -36.95}},
                                                                  {{-61.59, -64.63, -62.14}}}};
        constexpr std::array<double, 4>                a      = {70.0, 70.0, 70.0, 120.0};
        constexpr std::array<const char*, 4>           names  = {"super_economy", "economy", "balanced", "transparent"};
        for (std::size_t i = 0; i < 4; ++i) {
            std::printf("[ measured ] %s: the worst guard band alias at the card's order behind the nonlinear, the "
                        "near-linear and the FIR half-band: %.2f / %.2f / %.2f dB\n",
                        names[i], worst[i][0], worst[i][1], worst[i][2]);
            for (std::size_t kind = 0; kind < 3; ++kind) {
                EXPECT_LE(worst[i][kind], -a[i] / 2.0) << names[i] << " kind " << kind;
#if !defined(CATENAE_TEST_EMULATED)
                EXPECT_NEAR(worst[i][kind], pinned[i][kind], 0.05) << names[i] << " kind " << kind;
#endif
            }
        }
        static_cast<void>(pinned);
        // The lower order of the two a profile has, behind the half-bands that need the higher.
        const double se_near = worst_guard_band_alias<catenae::super_economy, k::near_linear, k::nonlinear>();
        const double se_fir  = worst_guard_band_alias<catenae::super_economy, k::fir, k::nonlinear>();
        const double tr_near = worst_guard_band_alias<catenae::transparent, k::near_linear, k::nonlinear>();
        const double tr_fir  = worst_guard_band_alias<catenae::transparent, k::fir, k::nonlinear>();
        std::printf("[ measured ] the lower order behind the near-linear and the FIR half-band: super_economy's 5 "
                    "leaves %.2f and %.2f dB, transparent's 7 %.2f and %.2f dB\n",
                    se_near, se_fir, tr_near, tr_fir);
        EXPECT_GT(se_near, -35.0);
        EXPECT_GT(se_fir, -35.0);
        EXPECT_GT(tr_near, -60.0);
        EXPECT_GT(tr_fir, -60.0);
    }

    // ---- The aliases a decimating chain leaves -------------------------------------------------

    template <typename Profile, half_band_kind Kind, guard_phase Form>
    using guard = catenae::guard_band<double, 1, Kind, Profile, Form>;

    /// The level, dB re the tone, of the alias a tone at 1/2 - f_low / 2 of the higher rate leaves
    /// at f_low through a chain decimating by 2.
    template <typename Chain>
    double alias_level(double f_low) {
        m::instance<Chain>        c;
        const std::vector<double> y = c.run(m::sine<double>(4 * k_span, 0.5 - f_low / 2.0, 0.5));
        const m::an::view<double> tail{y.data() + k_span, k_span};
        return m::db(m::an::fit_sine(tail, f_low).amplitude / 0.5);
    }

    /// A chain's worst alias in the passband, in the guard band and past the filter's stop edge.
    /// Tones on the grid of the analysed span.
    struct alias_levels {
        double in_pass   = -400.0;
        double guard     = -400.0;
        double past_edge = -400.0;
    };

    template <typename Chain>
    alias_levels measure_aliases(double pass, double edge) {
        const double grid = static_cast<double>(k_span);
        alias_levels r;
        for (const double t : {0.2, 0.6, 0.95}) {
            r.in_pass = std::max(r.in_pass, alias_level<Chain>(std::floor(t * pass * grid) / grid));
        }
        for (int k = 1; k <= k_guard_tones; ++k) {
            const double t     = (static_cast<double>(k) - 0.25) / static_cast<double>(k_guard_tones);
            const double f_low = std::floor((pass + (0.5 - pass) * t) * grid) / grid;
            const double level = alias_level<Chain>(f_low);
            r.guard            = std::max(r.guard, level);
            if (f_low >= edge) {
                r.past_edge = std::max(r.past_edge, level);
            }
        }
        return r;
    }

    /// Decimating by 2 with the FIR half-band and both recursive variants, alone and with each
    /// form after it at the setting for that half-band's kind: a tone whose alias lands in the
    /// passband is A down with or without the filter (the half-band's job); one whose alias lands
    /// past the filter's stop edge is A down with either form, and only with it; and between the
    /// passband and the stop edge the worst alias after either form is at or below -A/2.
    template <typename Profile>
    void aliases_land_above_the_passband_edge() {
        using k                          = half_band_kind;
        using fir_t                      = catenae::down2<double, 1, Profile>;
        using iir_t                      = catenae::iir_down2<double, 1, Profile, 1, iir_phase::nonlinear>;
        using near_t                     = catenae::iir_down2<double, 1, Profile, 1, iir_phase::near_linear>;
        constexpr auto              nl   = guard_phase::nonlinear;
        constexpr auto              li   = guard_phase::linear;
        const double                a    = static_cast<double>(Profile::attenuation_db);
        const double                p    = m::passband_of<Profile>;
        const std::array<double, 3> edge = {guard<Profile, k::fir, nl>::design::stop_edge,
                                            guard<Profile, k::nonlinear, nl>::design::stop_edge,
                                            guard<Profile, k::near_linear, nl>::design::stop_edge};
        // Slots: the FIR, the nonlinear and the near-linear half-band, each alone, with the
        // Chebyshev II and with the linear form.
        const std::array<alias_levels, 9> slot = {
            measure_aliases<catenae::chain<fir_t>>(p, edge[0]),
            measure_aliases<catenae::chain<fir_t, guard<Profile, k::fir, nl>>>(p, edge[0]),
            measure_aliases<catenae::chain<fir_t, guard<Profile, k::fir, li>>>(p, edge[0]),
            measure_aliases<catenae::chain<iir_t>>(p, edge[1]),
            measure_aliases<catenae::chain<iir_t, guard<Profile, k::nonlinear, nl>>>(p, edge[1]),
            measure_aliases<catenae::chain<iir_t, guard<Profile, k::nonlinear, li>>>(p, edge[1]),
            measure_aliases<catenae::chain<near_t>>(p, edge[2]),
            measure_aliases<catenae::chain<near_t, guard<Profile, k::near_linear, nl>>>(p, edge[2]),
            measure_aliases<catenae::chain<near_t, guard<Profile, k::near_linear, li>>>(p, edge[2])};
        double in_pass = -400.0;
        double with    = -400.0;
        for (std::size_t i = 0; i < slot.size(); ++i) {
            in_pass = std::max(in_pass, slot[i].in_pass);
            with    = i % 3 == 0 ? with : std::max(with, slot[i].past_edge);
        }
        std::printf("[ measured ] %s, decimating by 2, alone / + Chebyshev II / + linear form, behind the FIR, the "
                    "nonlinear and the near-linear half-band: in the passband at most %.1f dB; in the guard band "
                    "%.1f / %.1f / %.1f, %.1f / %.1f / %.1f, %.1f / %.1f / %.1f dB; past the stop edge alone %.1f, "
                    "%.1f, %.1f dB and with a filter at most %.1f dB\n",
                    m::profile_name<Profile>, in_pass, slot[0].guard, slot[1].guard, slot[2].guard, slot[3].guard,
                    slot[4].guard, slot[5].guard, slot[6].guard, slot[7].guard, slot[8].guard, slot[0].past_edge,
                    slot[3].past_edge, slot[6].past_edge, with);
        for (std::size_t i = 0; i < slot.size(); ++i) {
            EXPECT_LE(slot[i].in_pass, -a) << m::profile_name<Profile> << " slot " << i;
            if (i % 3 == 0) {
                EXPECT_GT(slot[i].past_edge, -10.0) << "the half-band alone leaves the guard band, slot " << i;
            }
            else {
                EXPECT_LE(slot[i].past_edge, -a) << "past the filter's stop edge, slot " << i;
                EXPECT_LE(slot[i].guard, -a / 2.0)
                    << "the order's rule behind every half-band, " << m::profile_name<Profile> << " slot " << i;
            }
        }
    }

    // SampleRateTap's guard_band.AliasesLandOnlyAboveThePassbandEdge.
    // @relation(CAT-GUARD-BAND-007, scope=function)
    TEST(guard_band_quality, AliasesLandOnlyAboveThePassbandEdge) {
        aliases_land_above_the_passband_edge<catenae::super_economy>();
        aliases_land_above_the_passband_edge<catenae::economy>();
        aliases_land_above_the_passband_edge<catenae::balanced>();
        aliases_land_above_the_passband_edge<catenae::transparent>();
    }

    // ---- Latency -------------------------------------------------------------------------------

    // SampleRateTap's guard_band.NominalLatencyAndGroupDelayMatchTheImpulseResponse: the Chebyshev
    // II's group delay from its impulse response at 0, 0.3, 0.7 and 1 of the passband is within
    // the stated deviation of the nominal, the nominal the delay at DC and the deviation the
    // edge's stray; economy's numbers as SampleRateTap states them.
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(guard_band_quality, TheChebyshevsGroupDelayIsWithinTheDeviation) {
        m::for_each_guard_setting([](auto s) {
            using setting                    = decltype(s);
            using chebyshev                  = typename setting::template filter<double, guard_phase::nonlinear>;
            const std::vector<double>    h   = response<chebyshev>();
            const catenae::stage_latency l   = chebyshev{}.latency();
            const auto                   nom = static_cast<double>(l.nominal);
            const auto                   dev = static_cast<double>(l.deviation);
            for (const double t : {0.0, 0.3, 0.7, 1.0}) {
                EXPECT_LE(std::fabs(m::group_delay(h, t * setting::passband) - nom), dev + 1e-5) << setting::name;
            }
            const double dc   = m::group_delay(h, 0.0);
            const double edge = m::group_delay(h, setting::passband);
            EXPECT_NEAR(dc, nom, 1e-6) << "the nominal is DC's, " << setting::name;
            EXPECT_NEAR(edge - dc, dev, 1e-4) << "the deviation is the edge's, " << setting::name;
            std::printf("[ measured ] %s, order %u: the Chebyshev II delays %.4f frames at DC and %.4f at the "
                        "passband edge (deviation %.4f)\n",
                        setting::name, setting::order, dc, edge, dev);
        });
        using economy = catenae::guard_band<double, 1, half_band_kind::fir, catenae::economy, guard_phase::nonlinear>;
        const std::vector<double>    h = response<economy>();
        const catenae::stage_latency l = economy{}.latency();
        EXPECT_NEAR(static_cast<double>(l.nominal), 0.5353, 0.0005);
        EXPECT_NEAR(m::group_delay(h, 3.0 / 8.0), 5.0430, 0.0005);
        EXPECT_NEAR(static_cast<double>(l.deviation), 4.5078, 0.0005);
    }

    // SampleRateTap's guard_band.TheLinearLatencyIsExact: (N - 1) / 2 frames, exact; the impulse
    // response delays every passband frequency by it.
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TEST(guard_band_quality, TheLinearFormDelaysEveryFrequencyByItsExactLatency) {
        m::for_each_guard_setting([](auto s) {
            using setting               = decltype(s);
            using fir                   = typename setting::template filter<double, guard_phase::linear>;
            const std::size_t         n = fir::table().size();
            const std::vector<double> h = response<fir>();
            EXPECT_EQ(fir::exact_latency.up * 2u, (n - 1) * fir::exact_latency.down) << setting::name;
            for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                EXPECT_NEAR(m::group_delay(h, t * setting::passband), static_cast<double>(n - 1) / 2.0, 1e-9)
                    << setting::name;
            }
        });
    }

    // SampleRateTap's guard_band_test.TheLinearFormsLengthLatencyAndWindowArePerFormat: the linear
    // form's N at the six settings, DspTap's double rows in float, double and Q31, and in Q15 its
    // Q15 rows at the 70 dB settings (longer where Q1.14 needs the margin) and the double rows at
    // transparent; the latency (N - 1) / 2 and the tail N - 1 follow it.
    // @relation(CAT-GUARD-BAND-002, scope=function)
    TYPED_TEST(guard_band_quality_formats, TheLinearFormsLengthLatencyAndTailArePerFormat) {
        constexpr std::array<std::size_t, 6> taps     = {30, 38, 50, 58, 72, 102};
        constexpr std::array<std::size_t, 6> taps_q15 = {32, 40, 50, 60, 72, 102};
        const auto&                          expect   = std::is_same<TypeParam, catenae::q15>::value ? taps_q15 : taps;
        std::size_t                          at       = 0;
        m::for_each_guard_setting([&expect, &at](auto s) {
            using setting = decltype(s);
            using fir     = typename setting::template filter<TypeParam, guard_phase::linear>;
            EXPECT_EQ(fir::table().size(), expect[at]) << setting::name;
            EXPECT_EQ(fir::exact_latency.up * 2u, (expect[at] - 1) * fir::exact_latency.down) << setting::name;
            EXPECT_EQ(fir::tail_frames(), expect[at] - 1) << setting::name;
            EXPECT_EQ(fir::practical_tail_frames(), expect[at] - 1) << setting::name;
            const catenae::stage_latency l = fir{}.latency();
            EXPECT_EQ(l.nominal, static_cast<float>(expect[at] - 1) / 2.0f) << setting::name;
            EXPECT_EQ(l.deviation, 0.0f) << setting::name;
            ++at;
        });
    }

    // ---- The fixed formats ---------------------------------------------------------------------

    /// A -1 dBFS sine through a Q15 filter against the same design in double (for the linear form
    /// the taps its Q15 table quantizes): the error's RMS in dB re full scale.
    template <typename Setting, guard_phase Form>
    double q15_floor_db() {
        using q                             = typename Setting::template filter<catenae::q15, Form>;
        const double                    amp = std::pow(10.0, -1.0 / 20.0);
        const std::vector<std::int16_t> xq  = m::sine<std::int16_t>(6000, 0.0123, amp);
        std::vector<double>             xd(xq.size());
        for (std::size_t i = 0; i < xq.size(); ++i) {
            xd[i] = m::to_unit(xq[i]);
        }
        m::instance<catenae::chain<q>>  c;
        const std::vector<std::int16_t> y = c.run(xq);
        std::vector<double>             yd;
        if constexpr (Form == guard_phase::linear) {
            const auto& h = q::design::taps;
            yd.assign(xd.size(), 0.0);
            for (std::size_t i = 0; i < xd.size(); ++i) {
                for (std::size_t k = 0; k < h.size() && k <= i; ++k) {
                    yd[i] += h[k] * xd[i - k];
                }
            }
        }
        else {
            m::instance<catenae::chain<typename Setting::template filter<double, Form>>> d;
            yd = d.run(xd);
        }
        double e2 = 0.0;
        for (std::size_t i = 0; i < y.size(); ++i) {
            const double e = m::to_unit(y[i]) - yd[i];
            e2 += e * e;
        }
        return 10.0 * std::log10(e2 / static_cast<double>(y.size()));
    }

    // SampleRateTap's guard_band.Q15FloorsAgainstDouble: the Chebyshev II's error is its output's
    // own rounding (-101 dB RMS for uniform rounding), the recursion adding little; the FIR's adds
    // its Q1.14 taps' quantization, at the 70 dB settings (the Q15 rows) and at transparent (the
    // double rows) apart.
    // @relation(CAT-GUARD-BAND-005, scope=function)
    TEST(guard_band_quality, Q15FloorsAgainstDouble) {
        double worst_nl    = -400.0;
        double worst_li    = -400.0;
        double worst_li_70 = -400.0;
        m::for_each_guard_setting([&](auto s) {
            using setting   = decltype(s);
            worst_nl        = std::max(worst_nl, q15_floor_db<setting, guard_phase::nonlinear>());
            const double li = q15_floor_db<setting, guard_phase::linear>();
            worst_li        = std::max(worst_li, li);
            if (setting::attenuation_db < 100.0) {
                worst_li_70 = std::max(worst_li_70, li);
            }
        });
        std::printf("[ measured ] Q15 against the double filter, -1 dBFS sine: Chebyshev II %.1f dB RMS, type II FIR "
                    "%.1f dB RMS at worst (%.1f at the 70 dB settings)\n",
                    worst_nl, worst_li, worst_li_70);
        EXPECT_LE(worst_nl, -96.0);
        EXPECT_LE(worst_li, -76.0) << "the Q1.14 taps' quantization";
        EXPECT_LE(worst_li_70, -81.0) << "the Q15 rows' Q1.14 taps";
    }

    // SampleRateTap's guard_band_fixed_test.QuantizedLinearTablesAttainTheirStatedStopbands: the
    // linear form's quantized taps, from the stop edge and over the passband: in Q31 (Q1.30 taps)
    // the design's stopband and ripple; in Q15 (Q1.14 taps) the 70 dB settings attain the tier,
    // pinned as SampleRateTap measured them, and transparent, with no Q15 row, the format's limit.
    // @relation(CAT-GUARD-BAND-004, CAT-GUARD-BAND-010, scope=function)
    TYPED_TEST(guard_band_quality_fixed_formats, QuantizedLinearTablesAttainTheirStatedStopbands) {
        constexpr std::array<double, 6> q15_stopband = {-89.2, -70.35, -72.3, -70.6, -70.85, -69.15};
        constexpr std::array<double, 6> q15_ripple   = {0.0090, 0.0099, 0.0097, 0.0097, 0.0126, 0.0149};
        // At transparent, orders 7 and 11, the ripple the requirement quotes, to its last digit, on
        // a host over 16,385 points of the passband.
        constexpr std::array<double, 2> q15_ripple_quoted = {0.0125, 0.0148};
        std::size_t                     at                = 0;
        m::for_each_guard_setting([&](auto s) {
            using setting = decltype(s);
            using fir     = typename setting::template filter<TypeParam, guard_phase::linear>;
            using traits  = catenae::sample_traits<catenae::storage_t<TypeParam>>;
            std::vector<double> h;
            for (const auto c : fir::table()) {
                h.push_back(static_cast<double>(c) / traits::coeff_scale);
            }
            const double edge  = fir::design::stop_edge;
            double       worst = 0.0;
            double       lo    = 1e300;
            double       hi    = 0.0;
            for (int k = 0; k <= k_tap_points; ++k) {
                const double t = static_cast<double>(k) / static_cast<double>(k_tap_points);
                worst          = std::max(worst, std::abs(m::dtft(h, edge + (0.5 - edge) * t)));
                const double v = std::abs(m::dtft(h, setting::passband * t));
                lo             = std::min(lo, v);
                hi             = std::max(hi, v);
            }
            const double attained = m::db(worst);
            const double ripple   = m::db(hi / lo);
            std::printf("[ measured ] %s %s, order %u: the quantized type II FIR attains %.2f dB from its stop edge, "
                        "flat to %.4f dB peak to peak\n",
                        k_format<TypeParam>, setting::name, setting::order, attained, ripple);
            if constexpr (std::is_same<TypeParam, catenae::q15>::value) {
                EXPECT_LE(attained, q15_stopband[at]) << setting::name;
                EXPECT_LE(ripple, q15_ripple[at]) << setting::name;
                if (setting::attenuation_db < 100.0) {
                    EXPECT_LE(attained, -setting::attenuation_db) << setting::name << ": the tier, in Q15";
                    EXPECT_LE(ripple, 0.01) << setting::name;
                }
#if !defined(CATENAE_TEST_EMULATED)
                else {
                    EXPECT_NEAR(ripple, q15_ripple_quoted[at - 4], 0.00005) << setting::name;
                }
#endif
            }
            else {
                EXPECT_LE(attained, -setting::attenuation_db) << setting::name;
                EXPECT_LE(ripple, 0.01) << setting::name;
            }
            ++at;
        });
        static_cast<void>(q15_stopband);
        static_cast<void>(q15_ripple);
        static_cast<void>(q15_ripple_quoted);
    }

} // namespace
