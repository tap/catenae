/// @file test_iir_quality.cpp
/// @brief The recursive half-bands' quality, measured on their own output
/// (include/catenae/iir_halfband.h): each stage's stopband and passband, a tone's alias and image by
/// sine fits, the near-linear phase error and round trip, the group delay over the passband and
/// Q15's floor.
//
// Copyright 2026 Timothy Place
//
// Carried from SampleRateTap's rational/tests/test_iir_stage.cpp at 4496888, as tests of catenae's
// stages through the chain's entry: the bounds are SampleRateTap's, the numbers printed are
// catenae's own.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/iir_cascade.h"
#include "catenae/iir_halfband.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::iir_phase;

#if defined(CATENAE_TEST_EMULATED)
    constexpr int         k_grid = 96;  // under an emulator in software double: a coarser scan
    constexpr std::size_t k_span = 512; // and a shorter fit
#else
    constexpr int         k_grid = 2048;
    constexpr std::size_t k_span = 2048;
#endif

    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    using up = catenae::chain<catenae::iir_up2<S, 1, Profile, Divisor, Phase>>;

    template <typename S, typename Profile, std::uint32_t Divisor, iir_phase Phase>
    using down = catenae::chain<catenae::iir_down2<S, 1, Profile, Divisor, Phase>>;

    /// H at the higher rate from the shipping interpolator: its impulse response is 2 h (the gain
    /// of 2 included), over three practical tails, so what is cut is below double's rounding.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    std::vector<double> response() {
        using stage = catenae::iir_up2<double, 1, Profile, Divisor, Phase>;
        std::vector<double> h =
            m::impulse_response<up<double, Profile, Divisor, Phase>>(3 * stage::practical_tail_frames() + 32);
        for (double& v : h) {
            v *= 0.5;
        }
        return h;
    }

    // ---- The spec, from each stage's impulse response ------------------------------------------

    /// The worst stopband and the passband's deviation from unity of H, on the grid over each band.
    struct band_measure {
        double stopband_db  = 0.0;
        double passband_dev = 0.0; ///< max ||H| - 1|
        double complement   = 0.0; ///< max ||H(f)|^2 + |H(1/2 - f)|^2 - 1|
    };

    band_measure measure_bands(const std::vector<double>& h, double f_pass) {
        band_measure r;
        double       worst = 0.0;
        for (int g = 0; g <= k_grid; ++g) {
            const double t  = static_cast<double>(g) / static_cast<double>(k_grid);
            const double fs = 0.5 - f_pass + f_pass * t; // [1/2 - f_pass, 1/2]
            const double fp = f_pass * t;                // [0, f_pass]
            worst           = std::max(worst, std::abs(m::dtft(h, fs)));
            const double hp = std::abs(m::dtft(h, fp));
            r.passband_dev  = std::max(r.passband_dev, std::fabs(hp - 1.0));
            const double hm = std::abs(m::dtft(h, 0.5 - fp));
            r.complement    = std::max(r.complement, std::fabs(hp * hp + hm * hm - 1.0));
        }
        r.stopband_db = m::db(worst);
        return r;
    }

    /// A stage at its divisor d: the stopband from 1/2 - f_pass to 1/2 of its higher rate at
    /// -(A + 1) dB or below (the designs' margin), f_pass = p / (2 d); the nonlinear variant power
    /// complementary, so its passband is flat to 10^(-A/10) / 2; the near-linear passband within
    /// the mirrored stopband's sum. Each design's attained stopband is the table's.
    template <typename Profile, std::uint32_t Divisor>
    void stage_meets_its_spec() {
        using nl_design      = typename catenae::iir_up2<double, 1, Profile, Divisor, iir_phase::nonlinear>::design;
        using nr_design      = typename catenae::iir_up2<double, 1, Profile, Divisor, iir_phase::near_linear>::design;
        const double       a = static_cast<double>(Profile::attenuation_db);
        const double       f_pass = m::passband_of<Profile> / (2.0 * static_cast<double>(Divisor));
        const band_measure nl     = measure_bands(response<Profile, Divisor, iir_phase::nonlinear>(), f_pass);
        const band_measure nr     = measure_bands(response<Profile, Divisor, iir_phase::near_linear>(), f_pass);
        const unsigned     d      = m::printable(Divisor);
        std::printf("[ measured ] %s d%u: nonlinear stopband %.2f dB, passband %.1e, |H|^2 + |H'|^2 - 1 %.1e; "
                    "near-linear stopband %.2f dB, passband %.1e\n",
                    m::profile_name<Profile>, d, nl.stopband_db, nl.passband_dev, nl.complement, nr.stopband_db,
                    nr.passband_dev);
        EXPECT_LE(nl.stopband_db, -(a + 1.0)) << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_LE(nr.stopband_db, -(a + 1.0)) << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_LE(nl.complement, 1e-12) << "power complementary, " << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_LE(nl.passband_dev, std::pow(10.0, -a / 10.0)) << "flat to 10^(-A/10) / 2";
        EXPECT_LE(nr.passband_dev, 2.0 * std::pow(10.0, -a / 20.0)) << "the mirrored stopband's sum";
        // The tables state what each design attains: the scan finds no more, and on the hosted
        // grid finds it within 0.05 dB.
        EXPECT_LE(nl.stopband_db, -nl_design::stopband_db + 1e-6) << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_LE(nr.stopband_db, nr_design::stopband_db + 1e-6) << m::profile_name<Profile> << " d" << Divisor;
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(nl.stopband_db, -nl_design::stopband_db, 0.05) << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_NEAR(nr.stopband_db, nr_design::stopband_db, 0.05) << m::profile_name<Profile> << " d" << Divisor;
#endif
    }

    template <typename Profile>
    void profile_meets_its_spec() {
        stage_meets_its_spec<Profile, 1>();
        stage_meets_its_spec<Profile, 2>();
        stage_meets_its_spec<Profile, 4>();
        stage_meets_its_spec<Profile, 8>();
    }

    // SampleRateTap's iir_double.EveryStageMeetsItsSpecAtEveryProfileAndDivisor.
    // @relation(CAT-IIR-HALFBAND-007, scope=function)
    TEST(iir_quality, EveryStageMeetsItsSpecAtEveryProfileAndDivisor) {
        profile_meets_its_spec<catenae::super_economy>();
        profile_meets_its_spec<catenae::economy>();
        profile_meets_its_spec<catenae::balanced>();
        profile_meets_its_spec<catenae::transparent>();
    }

    // ---- Aliasing and imaging, by sine fits ----------------------------------------------------

    /// The alias of a stopband tone (decimating) and the image of a passband tone (interpolating),
    /// in dB re the tone, both variants: a tone at 1/2 - f_low / 2 of the higher rate folds onto
    /// f_low of the lower rate; a tone at f_low of the lower rate images at 1/2 - f_low / 2. Every
    /// tone is on the grid of the analysed span, so the image's fit is orthogonal to the passband
    /// tone beside it.
    struct products {
        double alias_nonlinear;
        double alias_near_linear;
        double image_nonlinear;
        double image_near_linear;
    };

    template <typename Profile>
    products products_at(double t) {
        const double span  = static_cast<double>(k_span);
        const double f_low = std::floor(t * m::passband_of<Profile> * span) / span; // cycles per lower-rate frame
        const double f_in  = 0.5 - f_low / 2.0;                                     // the stopband tone, higher rate
        products     r{};
        {
            const std::vector<double>                                     x = m::sine<double>(4 * k_span, f_in, 0.5);
            m::instance<down<double, Profile, 1, iir_phase::nonlinear>>   dn;
            m::instance<down<double, Profile, 1, iir_phase::near_linear>> dr;
            r.alias_nonlinear   = m::tone_db(dn.run(x), k_span, f_low, 0.5);
            r.alias_near_linear = m::tone_db(dr.run(x), k_span, f_low, 0.5);
        }
        {
            const std::vector<double>                                   lo = m::sine<double>(2 * k_span, f_low, 0.5);
            m::instance<up<double, Profile, 1, iir_phase::nonlinear>>   un;
            m::instance<up<double, Profile, 1, iir_phase::near_linear>> ur;
            r.image_nonlinear   = m::tone_db(un.run(lo), 2 * k_span, f_in, 0.5);
            r.image_near_linear = m::tone_db(ur.run(lo), 2 * k_span, f_in, 0.5);
        }
        return r;
    }

    template <typename Profile>
    void aliases_and_images_are_a_down() {
        const double a = static_cast<double>(Profile::attenuation_db);
        for (const double t : {0.1, 0.5, 0.95}) {
            const products p = products_at<Profile>(t);
            EXPECT_LE(std::max(p.alias_nonlinear, p.alias_near_linear), -a) << m::profile_name<Profile> << " " << t;
            EXPECT_LE(std::max(p.image_nonlinear, p.image_near_linear), -a) << m::profile_name<Profile> << " " << t;
            if (t > 0.9) {
                std::printf("[ measured ] %s at 0.95 of the edge: alias %.1f / %.1f dB, image %.1f / %.1f dB "
                            "(nonlinear / near-linear)\n",
                            m::profile_name<Profile>, p.alias_nonlinear, p.alias_near_linear, p.image_nonlinear,
                            p.image_near_linear);
            }
        }
    }

    // SampleRateTap's iir_double.AliasingAndImagingMeasuredBySineFits.
    // @relation(CAT-IIR-HALFBAND-007, scope=function)
    TEST(iir_quality, AliasingAndImagingMeasuredBySineFits) {
        aliases_and_images_are_a_down<catenae::super_economy>();
        aliases_and_images_are_a_down<catenae::economy>();
        aliases_and_images_are_a_down<catenae::balanced>();
        aliases_and_images_are_a_down<catenae::transparent>();
    }

    // ---- The near-linear phase -----------------------------------------------------------------

    /// The near-linear stage's passband phase error, arg H(f) + 2 pi f 2K, in radians at worst: it
    /// is asin of the stopband at the mirror frequency, which the same scan measures.
    template <typename Profile, std::uint32_t Divisor>
    double phase_error() {
        using stage                     = catenae::iir_up2<double, 1, Profile, Divisor, iir_phase::near_linear>;
        const std::vector<double> h     = response<Profile, Divisor, iir_phase::near_linear>();
        const double              delay = 2.0 * static_cast<double>(stage::design::delay);
        const double              edge  = m::passband_of<Profile> / (2.0 * static_cast<double>(Divisor));
        const int                 grid  = k_grid / 2;
        double                    err   = 0.0;
        double                    stop  = 0.0;
        for (int g = 0; g <= grid; ++g) {
            const double f   = edge * static_cast<double>(g) / static_cast<double>(grid);
            const double phi = std::arg(m::dtft(h, f) * std::polar(1.0, 2.0 * m::an::pi * f * delay));
            err              = std::max(err, std::fabs(phi));
            stop             = std::max(stop, std::asin(std::min(1.0, std::abs(m::dtft(h, 0.5 - f)))));
        }
        EXPECT_LE(err, stop * (1.0 + 1e-6)) << "the phase error is at most asin of the mirrored stopband, "
                                            << m::profile_name<Profile> << " d" << Divisor;
        return err * 180.0 / m::an::pi;
    }

    template <typename Profile>
    double profile_phase_error() {
        return std::max({phase_error<Profile, 1>(), phase_error<Profile, 2>(), phase_error<Profile, 4>(),
                         phase_error<Profile, 8>()});
    }

    // SampleRateTap's iir_double.NearLinearPhaseErrorPerStageIsTheMirroredStopband. A round trip
    // through one stage each way cancels to 2 sin(phi): -60 dB needs 0.057 degrees summed, -100 dB
    // 0.00057.
    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TEST(iir_quality, NearLinearPhaseErrorPerStageIsTheMirroredStopband) {
        const double worst_70 =
            std::max({profile_phase_error<catenae::super_economy>(), profile_phase_error<catenae::economy>(),
                      profile_phase_error<catenae::balanced>()});
        const double worst_tr = profile_phase_error<catenae::transparent>();
        std::printf("[ measured ] near-linear passband phase error per stage: %.4f deg at the 70 dB profiles, %.6f "
                    "deg at transparent\n",
                    worst_70, worst_tr);
        EXPECT_LE(2.0 * worst_70, 0.057);
        EXPECT_LE(2.0 * worst_tr, 0.00057);
    }

    // ---- The group delay over the passband -----------------------------------------------------

    struct delays {
        double dc;
        double edge;
    };

    /// The interpolator's group delay from its impulse response at 0, 0.3, 0.7 and 1 of its
    /// passband: within the stated deviation of the nominal, the nonlinear nominal the delay at DC;
    /// and the decimator's latency half of it. Returns the delay at DC and at the edge.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    delays group_delay_is_within_the_deviation() {
        using stage                      = catenae::iir_up2<double, 1, Profile, Divisor, Phase>;
        const std::vector<double>    h   = response<Profile, Divisor, Phase>();
        const catenae::stage_latency l   = stage{}.latency();
        const auto                   nom = static_cast<double>(l.nominal);
        const double                 dev = static_cast<double>(l.deviation) + 1e-5; // the card's numbers are float
        delays                       r{};
        for (const double t : {0.0, 0.3, 0.7, 1.0}) {
            const double f  = t * m::passband_of<Profile> / (2.0 * static_cast<double>(Divisor));
            const double gd = m::group_delay(h, f);
            EXPECT_LE(std::fabs(gd - nom), dev) << m::profile_name<Profile> << " d" << Divisor << " at " << t;
            if constexpr (Phase == iir_phase::nonlinear) {
                EXPECT_GE(gd, nom - 1e-5) << "the delay rises from DC, " << m::profile_name<Profile> << " d" << Divisor;
            }
            if (t < 0.1) {
                r.dc = gd;
            }
            if (t > 0.9) {
                r.edge = gd;
            }
        }
        if constexpr (Phase == iir_phase::nonlinear) {
            EXPECT_NEAR(r.dc, nom, 1e-5) << "the nominal is the delay at DC";
            EXPECT_NEAR(r.edge - r.dc, static_cast<double>(l.deviation), 1e-4)
                << "the largest stray is the edge's, " << m::profile_name<Profile> << " d" << Divisor;
        }
        return r;
    }

    template <typename Profile>
    delays profile_group_delays() {
        static_cast<void>(group_delay_is_within_the_deviation<Profile, 2, iir_phase::nonlinear>());
        static_cast<void>(group_delay_is_within_the_deviation<Profile, 4, iir_phase::nonlinear>());
        static_cast<void>(group_delay_is_within_the_deviation<Profile, 8, iir_phase::nonlinear>());
        static_cast<void>(group_delay_is_within_the_deviation<Profile, 1, iir_phase::near_linear>());
        static_cast<void>(group_delay_is_within_the_deviation<Profile, 2, iir_phase::near_linear>());
        static_cast<void>(group_delay_is_within_the_deviation<Profile, 4, iir_phase::near_linear>());
        static_cast<void>(group_delay_is_within_the_deviation<Profile, 8, iir_phase::near_linear>());
        return group_delay_is_within_the_deviation<Profile, 1, iir_phase::nonlinear>();
    }

    // SampleRateTap's iir_double.NominalLatencyAndGroupDelayMatchTheImpulseResponse, with the
    // numbers its plan and catenae's guide state.
    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TEST(iir_quality, ThePassbandsGroupDelayIsWithinTheDeviation) {
        const delays se = profile_group_delays<catenae::super_economy>();
        const delays ec = profile_group_delays<catenae::economy>();
        const delays ba = profile_group_delays<catenae::balanced>();
        const delays tr = profile_group_delays<catenae::transparent>();
        std::printf("[ measured ] the nonlinear interpolator's group delay at DC and at the passband edge, in its "
                    "output frames: %.4f and %.4f, %.4f and %.4f, %.4f and %.4f, %.4f and %.4f\n",
                    se.dc, se.edge, ec.dc, ec.edge, ba.dc, ba.edge, tr.dc, tr.edge);
        // The guide's Rate within a family: 2.53, 2.40, 2.31 and 4.16 frames at DC, rising to 4.21,
        // 4.96, 5.54 and 11.92 at the passband edge.
        EXPECT_NEAR(se.dc, 2.53, 0.005);
        EXPECT_NEAR(ec.dc, 2.40, 0.005);
        EXPECT_NEAR(ba.dc, 2.31, 0.005);
        EXPECT_NEAR(tr.dc, 4.16, 0.005);
        EXPECT_NEAR(se.edge, 4.21, 0.005);
        EXPECT_NEAR(ec.edge, 4.96, 0.005);
        EXPECT_NEAR(ba.edge, 5.54, 0.005);
        EXPECT_NEAR(tr.edge, 11.92, 0.005);
        // Economy at divisor 1, as SampleRateTap's plan states them: the nonlinear decimator 1.20
        // frames at DC and 2.48 at the edge; the near-linear one exactly 7 frames within 0.0088.
        const catenae::stage_latency dn = catenae::iir_down2<double, 1>{}.latency();
        const catenae::stage_latency dr =
            catenae::iir_down2<double, 1, catenae::economy, 1, iir_phase::near_linear>{}.latency();
        EXPECT_NEAR(static_cast<double>(dn.nominal), 1.20, 0.005);
        EXPECT_NEAR(static_cast<double>(dn.nominal) + static_cast<double>(dn.deviation), 2.48, 0.005);
        EXPECT_EQ(dr.nominal, 7.0f);
        EXPECT_NEAR(static_cast<double>(dr.deviation), 0.0088, 0.0001);
    }

    // ---- The near-linear round trip ------------------------------------------------------------

    template <typename Profile, std::size_t Factor>
    using down_by = catenae::iir_down_by<double, 1, Factor, Profile, iir_phase::near_linear>;

    template <typename Profile, std::size_t Factor>
    using up_by = catenae::iir_up_by<double, 1, Factor, Profile, iir_phase::near_linear>;

    /// The round trip's delay in full-rate frames, from the cascades' latencies: the delay paths
    /// composed, a whole number.
    template <typename Profile, std::size_t Factor>
    std::size_t round_trip_delay() {
        const double factor = static_cast<double>(Factor);
        const double t      = factor * static_cast<double>(down_by<Profile, Factor>{}.latency().nominal)
                         + static_cast<double>(up_by<Profile, Factor>{}.latency().nominal);
        EXPECT_EQ(t, std::floor(t)) << "the delay paths compose to whole full-rate frames";
        return static_cast<std::size_t>(t);
    }

    /// A tone down and up through the near-linear cascades by Factor.
    template <typename Profile, std::size_t Factor>
    std::vector<double> round_trip(const std::vector<double>& x) {
        m::instance<down_by<Profile, Factor>> dn;
        m::instance<up_by<Profile, Factor>>   up_again;
        return up_again.run(dn.run(x));
    }

    /// What is left at f (cycles per full-rate frame) of a tone removed by its round trip: the tone
    /// delayed by the composed latency plus `off`, minus the round trip, in dB re the tone.
    template <typename Profile, std::size_t Factor>
    double round_trip_residual_db(double f, std::size_t off = 0) {
        const std::size_t         n    = 512 * Factor + 4096;
        const std::vector<double> x    = m::sine<double>(n, f, 0.5);
        const std::vector<double> back = round_trip<Profile, Factor>(x);
        const std::size_t         t    = round_trip_delay<Profile, Factor>() + off;
        const std::size_t         skip = 256 * Factor + t;
        std::vector<double>       r;
        for (std::size_t i = skip; i < back.size(); ++i) {
            r.push_back(x[i - t] - back[i]);
        }
        return m::tone_db(r, 0, f, 0.5);
    }

    template <typename Profile>
    double worst_round_trip_db() {
        double worst = -400.0;
#if defined(CATENAE_TEST_EMULATED)
        for (const double t : {0.3, 0.99}) { // under an emulator, two tones a cascade
#else
        for (const double t : {0.05, 0.3, 0.6, 0.9, 0.99}) {
#endif
            const double f = t * m::passband_of<Profile>;
            worst          = std::max(worst, round_trip_residual_db<Profile, 2>(f / 2.0));
            worst          = std::max(worst, round_trip_residual_db<Profile, 4>(f / 4.0));
            worst          = std::max(worst, round_trip_residual_db<Profile, 8>(f / 8.0));
            worst          = std::max(worst, round_trip_residual_db<Profile, 16>(f / 16.0));
        }
        return worst;
    }

    // SampleRateTap's iir_double.RoundTripCancelsToTheProfilesThreshold: through the near-linear
    // cascades by 2, 4, 8 and 16, removing a tone of the usable band (up to p of the low rate)
    // leaves it -60 dB down at the 70 dB profiles and -100 dB at transparent. SampleRateTap
    // subtracts through DspTap's subband_delta; here the subtraction is written out, the delay the
    // cascades' own latencies.
    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TEST(iir_quality, RoundTripCancelsToTheProfilesThreshold) {
        const double se = worst_round_trip_db<catenae::super_economy>();
        const double ec = worst_round_trip_db<catenae::economy>();
        const double ba = worst_round_trip_db<catenae::balanced>();
        const double tr = worst_round_trip_db<catenae::transparent>();
        std::printf("[ measured ] the near-linear round trip leaves a removed tone %.1f (super_economy), %.1f "
                    "(economy), %.1f (balanced) and %.1f dB (transparent) down at worst\n",
                    se, ec, ba, tr);
        EXPECT_LE(se, -60.0);
        EXPECT_LE(ec, -60.0);
        EXPECT_LE(ba, -60.0);
        EXPECT_LE(tr, -100.0);
    }

    // SampleRateTap's iir_double.RoundTripNeedsTheExactDelayPath: the delay is the delay paths'
    // sum, and one frame off the removal fails (the tone's difference over a frame, 2 sin(pi f)).
    // @relation(CAT-IIR-HALFBAND-002, scope=function)
    TEST(iir_quality, RoundTripNeedsTheExactDelayPath) {
        using at_1 = catenae::iir_down2<double, 1, catenae::economy, 1, iir_phase::near_linear>::design;
        using at_2 = catenae::iir_down2<double, 1, catenae::economy, 2, iir_phase::near_linear>::design;
        // Down by 4 the stage at divisor 2 delays K path frames at half the rate and the one at
        // divisor 1 at a quarter; up, each delays 2K of its output frames: 2 (2 K2 + 4 K1).
        const std::size_t t = round_trip_delay<catenae::economy, 4>();
        EXPECT_EQ(t, static_cast<std::size_t>(2 * (2 * at_2::delay + 4 * at_1::delay)));
        EXPECT_EQ(t, 68u);
        const double f = 0.5 * m::passband_of<catenae::economy> / 4.0;
        EXPECT_LE((round_trip_residual_db<catenae::economy, 4>(f)), -60.0);
        EXPECT_GE((round_trip_residual_db<catenae::economy, 4>(f, 1)), -40.0) << "T + 1 does not cancel";
    }

    // ---- Q15's floor ---------------------------------------------------------------------------

    /// A -1 dBFS sine through a Q15 stage against the double stage fed the same rounded frames:
    /// the error's RMS in dB re full scale.
    template <typename Stage, typename Oracle>
    double floor_db() {
        const double                    amp = std::pow(10.0, -1.0 / 20.0);
        const std::vector<std::int16_t> xq  = m::sine<std::int16_t>(6000, 0.0123, amp);
        std::vector<double>             xd(xq.size());
        for (std::size_t i = 0; i < xq.size(); ++i) {
            xd[i] = m::to_unit(xq[i]);
        }
        m::instance<catenae::chain<Stage>>  q;
        m::instance<catenae::chain<Oracle>> d;
        const std::vector<std::int16_t>     y  = q.run(xq);
        const std::vector<double>           yd = d.run(xd);
        double                              e2 = 0.0;
        for (std::size_t i = 0; i < y.size(); ++i) {
            const double e = m::to_unit(y[i]) - yd[i];
            e2 += e * e;
        }
        return 10.0 * std::log10(e2 / static_cast<double>(y.size()));
    }

    template <typename Profile>
    double profile_floor_db() {
        using q = catenae::q15;
        using n = iir_phase;
        return std::max({floor_db<catenae::iir_down2<q, 1, Profile, 1, n::nonlinear>,
                                  catenae::iir_down2<double, 1, Profile, 1, n::nonlinear>>(),
                         floor_db<catenae::iir_up2<q, 1, Profile, 1, n::nonlinear>,
                                  catenae::iir_up2<double, 1, Profile, 1, n::nonlinear>>(),
                         floor_db<catenae::iir_down2<q, 1, Profile, 1, n::near_linear>,
                                  catenae::iir_down2<double, 1, Profile, 1, n::near_linear>>(),
                         floor_db<catenae::iir_up2<q, 1, Profile, 1, n::near_linear>,
                                  catenae::iir_up2<double, 1, Profile, 1, n::near_linear>>()});
    }

    // SampleRateTap's iir_double.Q15FloorIsTheOutputsOwnRounding: the error against the double
    // stage is the output's own rounding (-101 dB RMS for uniform rounding), the recursion adding
    // nothing measurable.
    // @relation(CAT-IIR-HALFBAND-004, scope=function)
    TEST(iir_quality, Q15FloorIsTheOutputsOwnRounding) {
        const double worst =
            std::max({profile_floor_db<catenae::super_economy>(), profile_floor_db<catenae::economy>(),
                      profile_floor_db<catenae::balanced>(), profile_floor_db<catenae::transparent>()});
        std::printf("[ measured ] Q15 floor against the double stage: %.1f dB RMS at worst\n", worst);
        EXPECT_LE(worst, -96.0);
    }

} // namespace
