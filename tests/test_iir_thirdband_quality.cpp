/// @file test_iir_thirdband_quality.cpp
/// @brief The recursive third-band's quality, measured on its own output
/// (include/catenae/iir_thirdband.h): each stage's stopband and passband in either variant, a
/// tone's two aliases and two images by sine fits, the round trip down and up, the near-linear
/// delay, and the card's two limits with what they let through.
//
// Copyright 2026 Timothy Place
//
// The measurements are tests/test_iir_quality.cpp's, written for three paths: the same grid, spans,
// tones and instruments, so a number printed here stands beside the half-band's.

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/guard_band.h"
#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;
    using catenae::iir_phase;

#if defined(CATENAE_TEST_EMULATED)
    constexpr int         k_grid        = 96;  // under an emulator in software double: a coarser scan,
    constexpr std::size_t k_span        = 512; // a shorter fit
    constexpr int         k_rule_points = 100; // and a coarser guard band
#else
    constexpr int         k_grid        = 2048;
    constexpr std::size_t k_span        = 2048;
    constexpr int         k_rule_points = 1000;
#endif

    template <typename Profile, std::uint32_t Divisor, iir_phase Phase = iir_phase::nonlinear>
    using up = catenae::chain<catenae::iir_up3<double, 1, Profile, Divisor, Phase>>;

    template <typename Profile, std::uint32_t Divisor, iir_phase Phase = iir_phase::nonlinear>
    using down = catenae::chain<catenae::iir_down3<double, 1, Profile, Divisor, Phase>>;

    /// Down by 3 and up again.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    using down_and_up = catenae::chain<catenae::iir_down3<double, 1, Profile, Divisor, Phase>,
                                       catenae::iir_up3<double, 1, Profile, Divisor, Phase>>;

    template <iir_phase Phase>
    constexpr const char* phase_name = Phase == iir_phase::nonlinear ? "nonlinear" : "near-linear";

    /// H at the higher rate from the shipping interpolator: its impulse response is 3 h (the gain
    /// of 3 included), over three practical tails, so what is cut is below double's rounding.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase = iir_phase::nonlinear>
    std::vector<double> response() {
        using stage = catenae::iir_up3<double, 1, Profile, Divisor, Phase>;
        std::vector<double> h =
            m::impulse_response<up<Profile, Divisor, Phase>>(3 * stage::practical_tail_frames() + 32);
        for (double& v : h) {
            v /= 3.0;
        }
        return h;
    }

    /// A stage's passband edge over its higher rate: p / (3 d).
    template <typename Profile, std::uint32_t Divisor>
    constexpr double f_pass_of = m::passband_of<Profile> / (3.0 * static_cast<double>(Divisor));

    // ---- The spec, from each stage's impulse response ------------------------------------------

    /// The worst stopband and the passband's deviation from unity of H, on the grid over each band.
    struct band_measure {
        double stopband_db  = 0.0; ///< over 1/3 - f_pass to 1/3 + f_pass
        double passband_dev = 0.0; ///< max ||H| - 1|
        double complement   = 0.0; ///< max ||H(f)|^2 + |H(1/3 - f)|^2 + |H(1/3 + f)|^2 - 1|
    };

    /// A passband frequency f has two mirrors in the stopband, 1/3 - f and 1/3 + f: the scan takes
    /// the three together, so each side of the stopband is scanned as finely as the half-band's.
    band_measure measure_bands(const std::vector<double>& h, double f_pass) {
        band_measure r;
        double       worst = 0.0;
        for (int g = 0; g <= k_grid; ++g) {
            const double fp = f_pass * static_cast<double>(g) / static_cast<double>(k_grid); // [0, f_pass]
            const double hp = std::abs(m::dtft(h, fp));
            const double hb = std::abs(m::dtft(h, 1.0 / 3.0 - fp));
            const double ha = std::abs(m::dtft(h, 1.0 / 3.0 + fp));
            worst           = std::max({worst, hb, ha});
            r.passband_dev  = std::max(r.passband_dev, std::fabs(hp - 1.0));
            r.complement    = std::max(r.complement, std::fabs(hp * hp + hb * hb + ha * ha - 1.0));
        }
        r.stopband_db = m::db(worst);
        return r;
    }

    /// A stage at its divisor d: the stopband on 1/3 +- f_pass of its higher rate at -(A + 1) dB or
    /// below (the designs' margin), f_pass = p / (3 d); the three paths power complementary, H at
    /// f and at its two mirrors, so the passband is flat to 10^(-A/10). Each design's attained
    /// stopband is the table's.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    double stage_meets_its_spec() {
        using design          = typename catenae::iir_up3<double, 1, Profile, Divisor, Phase>::design;
        const double       a  = static_cast<double>(Profile::attenuation_db);
        const double       fp = f_pass_of<Profile, Divisor>;
        const band_measure b  = measure_bands(response<Profile, Divisor, Phase>(), fp);
        std::printf("[ measured ] %s %s d%u: stopband %.2f dB, passband %.1e, |H|^2 + |H-|^2 + |H+|^2 - 1 %.1e\n",
                    phase_name<Phase>, m::profile_name<Profile>, m::printable(Divisor), b.stopband_db, b.passband_dev,
                    b.complement);
        EXPECT_NEAR(design::f_pass, fp, 1e-15) << "the design's band is the card's";
        EXPECT_LE(b.stopband_db, -(a + 1.0)) << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_LE(b.complement, 1e-12) << "power complementary, " << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_LE(b.passband_dev, std::pow(10.0, -a / 10.0)) << "flat to 10^(-A/10)";
        // The table states what each design attains: the scan finds no more, and on the hosted
        // grid finds it within 0.05 dB.
        EXPECT_LE(b.stopband_db, design::stopband_db + 1e-6) << m::profile_name<Profile> << " d" << Divisor;
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(b.stopband_db, design::stopband_db, 0.05) << m::profile_name<Profile> << " d" << Divisor;
#endif
        return b.stopband_db;
    }

    template <typename Profile, iir_phase Phase>
    void profile_meets_its_spec() {
        const double worst =
            std::max({stage_meets_its_spec<Profile, 1, Phase>(), stage_meets_its_spec<Profile, 2, Phase>(),
                      stage_meets_its_spec<Profile, 4, Phase>(), stage_meets_its_spec<Profile, 8, Phase>()});
        std::printf("[ measured ] %s %s: the worst stopband of its four divisors %.2f dB\n", phase_name<Phase>,
                    m::profile_name<Profile>, worst);
    }

    // @relation(CAT-IIR-THIRDBAND-006, scope=function)
    TEST(iir_thirdband_quality, EveryStageMeetsItsSpecAtEveryProfileAndDivisor) {
        profile_meets_its_spec<catenae::super_economy, iir_phase::nonlinear>();
        profile_meets_its_spec<catenae::economy, iir_phase::nonlinear>();
        profile_meets_its_spec<catenae::balanced, iir_phase::nonlinear>();
        profile_meets_its_spec<catenae::transparent, iir_phase::nonlinear>();
    }

    // A delay and two allpasses are three allpass paths still, so the near-linear stage is power
    // complementary as the nonlinear one is, and its passband as flat.
    // @relation(CAT-IIR-THIRDBAND-006, scope=function)
    TEST(iir_thirdband_quality, EveryNearLinearStageMeetsItsSpecAtEveryProfileAndDivisor) {
        profile_meets_its_spec<catenae::super_economy, iir_phase::near_linear>();
        profile_meets_its_spec<catenae::economy, iir_phase::near_linear>();
        profile_meets_its_spec<catenae::balanced, iir_phase::near_linear>();
        profile_meets_its_spec<catenae::transparent, iir_phase::near_linear>();
    }

    // ---- Aliasing and imaging, by sine fits ----------------------------------------------------

    /// The two aliases of a passband tone (decimating) and its two images (interpolating), in dB
    /// re the tone: a tone at (1 - f_low) / 3 or at (1 + f_low) / 3 of the higher rate folds onto
    /// f_low of the lower rate; a tone at f_low of the lower rate images at both. Every tone is on
    /// the grid of the analysed span, so an image's fit is orthogonal to the passband tone and to
    /// the other image.
    struct products {
        double alias_below;
        double alias_above;
        double image_below;
        double image_above;

        double worst() const {
            return std::max({alias_below, alias_above, image_below, image_above});
        }
    };

    /// The products of the tone at `f_low`, cycles per lower-rate frame.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase = iir_phase::nonlinear>
    products products_of(double f_low) {
        const double below = (1.0 - f_low) / 3.0; // the stopband tones, higher rate
        const double above = (1.0 + f_low) / 3.0;
        products     r{};
        {
            m::instance<down<Profile, Divisor, Phase>> lower;
            m::instance<down<Profile, Divisor, Phase>> upper;
            r.alias_below = m::tone_db(lower.run(m::sine<double>(6 * k_span, below, 0.5)), k_span, f_low, 0.5);
            r.alias_above = m::tone_db(upper.run(m::sine<double>(6 * k_span, above, 0.5)), k_span, f_low, 0.5);
        }
        {
            m::instance<up<Profile, Divisor, Phase>> u;
            const std::vector<double>                y = u.run(m::sine<double>(2 * k_span, f_low, 0.5));
            r.image_below                              = m::tone_db(y, 3 * k_span, below, 0.5);
            r.image_above                              = m::tone_db(y, 3 * k_span, above, 0.5);
        }
        return r;
    }

    /// The tone at t of the stage's passband, on the span's grid.
    template <typename Profile, std::uint32_t Divisor>
    double passband_tone(double t) {
        const double span = static_cast<double>(k_span);
        return std::floor(t * 3.0 * f_pass_of<Profile, Divisor> * span) / span; // cycles per lower-rate frame
    }

    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    double aliases_and_images_are_a_down() {
        const double a     = static_cast<double>(Profile::attenuation_db);
        double       worst = -400.0;
        for (const double t : {0.1, 0.5, 0.95}) {
            const products p = products_of<Profile, Divisor, Phase>(passband_tone<Profile, Divisor>(t));
            EXPECT_LE(std::max(p.alias_below, p.alias_above), -a)
                << m::profile_name<Profile> << " d" << Divisor << " " << t;
            EXPECT_LE(std::max(p.image_below, p.image_above), -a)
                << m::profile_name<Profile> << " d" << Divisor << " " << t;
            worst = std::max(worst, p.worst());
            if (t > 0.9 && Divisor == 1) {
                std::printf("[ measured ] %s %s at 0.95 of the edge: alias %.1f / %.1f dB, image %.1f / %.1f dB "
                            "(from below 1/3 / from above)\n",
                            phase_name<Phase>, m::profile_name<Profile>, p.alias_below, p.alias_above, p.image_below,
                            p.image_above);
            }
        }
        return worst;
    }

    template <typename Profile, iir_phase Phase>
    void profile_aliases_and_images_are_a_down() {
        const double d1 = aliases_and_images_are_a_down<Profile, 1, Phase>();
        const double d2 = aliases_and_images_are_a_down<Profile, 2, Phase>();
        const double d4 = aliases_and_images_are_a_down<Profile, 4, Phase>();
        const double d8 = aliases_and_images_are_a_down<Profile, 8, Phase>();
        std::printf("[ measured ] %s %s: the worst alias or image of three tones %.1f, %.1f, %.1f and %.1f dB at "
                    "divisors 1, 2, 4 and 8\n",
                    phase_name<Phase>, m::profile_name<Profile>, d1, d2, d4, d8);
    }

    // @relation(CAT-IIR-THIRDBAND-006, scope=function)
    TEST(iir_thirdband_quality, AliasingAndImagingMeasuredBySineFits) {
        profile_aliases_and_images_are_a_down<catenae::super_economy, iir_phase::nonlinear>();
        profile_aliases_and_images_are_a_down<catenae::economy, iir_phase::nonlinear>();
        profile_aliases_and_images_are_a_down<catenae::balanced, iir_phase::nonlinear>();
        profile_aliases_and_images_are_a_down<catenae::transparent, iir_phase::nonlinear>();
    }

    // @relation(CAT-IIR-THIRDBAND-006, scope=function)
    TEST(iir_thirdband_quality, NearLinearAliasingAndImagingMeasuredBySineFits) {
        profile_aliases_and_images_are_a_down<catenae::super_economy, iir_phase::near_linear>();
        profile_aliases_and_images_are_a_down<catenae::economy, iir_phase::near_linear>();
        profile_aliases_and_images_are_a_down<catenae::balanced, iir_phase::near_linear>();
        profile_aliases_and_images_are_a_down<catenae::transparent, iir_phase::near_linear>();
    }

    // ---- The round trip ------------------------------------------------------------------------

    /// A passband tone down by 3 and up again: how far its level moves, and the larger of the two
    /// images the trip leaves beside it, in dB re the tone.
    struct trip {
        double level_db;
        double image_db;
    };

    /// Four spans of the lower rate through the trip, the last of them fitted: by then the start's
    /// transient is below double's rounding at every design, on the shorter span too.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    trip round_trip(double t) {
        const double                                      f_low = passband_tone<Profile, Divisor>(t);
        const std::size_t                                 from  = 9 * k_span;
        m::instance<down_and_up<Profile, Divisor, Phase>> c;
        const std::vector<double>                         y = c.run(m::sine<double>(12 * k_span, f_low / 3.0, 0.5));
        return {std::fabs(m::tone_db(y, from, f_low / 3.0, 0.5)),
                std::max(m::tone_db(y, from, (1.0 - f_low) / 3.0, 0.5), m::tone_db(y, from, (1.0 + f_low) / 3.0, 0.5))};
    }

    template <typename Profile, iir_phase Phase>
    trip worst_round_trip() {
        trip worst{0.0, -400.0};
#if defined(CATENAE_TEST_EMULATED)
        for (const double t : {0.3, 0.99}) { // under an emulator, two tones a stage
#else
        for (const double t : {0.05, 0.3, 0.6, 0.9, 0.99}) {
#endif
            for (const trip r : {round_trip<Profile, 1, Phase>(t), round_trip<Profile, 2, Phase>(t),
                                 round_trip<Profile, 4, Phase>(t), round_trip<Profile, 8, Phase>(t)}) {
                worst.level_db = std::max(worst.level_db, r.level_db);
                worst.image_db = std::max(worst.image_db, r.image_db);
            }
        }
        const double a = static_cast<double>(Profile::attenuation_db);
        // Two passes of a passband flat to 10^(-A/10): 1.7e-6 dB at 70 dB, 1.7e-11 at 120.
        EXPECT_LE(worst.level_db, -40.0 * std::log10(1.0 - std::pow(10.0, -a / 10.0))) << m::profile_name<Profile>;
        EXPECT_LE(worst.image_db, -a) << m::profile_name<Profile>;
        return worst;
    }

    template <iir_phase Phase>
    void round_trips_keep_a_passband_tone() {
        const trip se = worst_round_trip<catenae::super_economy, Phase>();
        const trip ec = worst_round_trip<catenae::economy, Phase>();
        const trip ba = worst_round_trip<catenae::balanced, Phase>();
        const trip tr = worst_round_trip<catenae::transparent, Phase>();
        std::printf("[ measured ] %s: the round trip moves a passband tone's level %.1e (super_economy), %.1e "
                    "(economy), %.1e (balanced) and %.1e dB (transparent) at worst\n",
                    phase_name<Phase>, se.level_db, ec.level_db, ba.level_db, tr.level_db);
        std::printf("[ measured ] %s: the round trip leaves the tone's images %.1f, %.1f, %.1f and %.1f dB down at "
                    "worst\n",
                    phase_name<Phase>, se.image_db, ec.image_db, ba.image_db, tr.image_db);
    }

    // A round trip is measured by fits in either variant, the near-linear one's too: its delay is
    // whole only within its deviation, so a subtraction would measure the phase and not the level.
    // Down by 3 and up again at each divisor, a tone of the passband comes back at its own level,
    // and what the trip adds is its two images, A down.
    // @relation(CAT-IIR-THIRDBAND-006, scope=function)
    TEST(iir_thirdband_quality, RoundTripKeepsAPassbandToneAndLeavesItsImagesADown) {
        round_trips_keep_a_passband_tone<iir_phase::nonlinear>();
        round_trips_keep_a_passband_tone<iir_phase::near_linear>();
    }

    // ---- The near-linear delay -----------------------------------------------------------------

    /// The group delay of h at f, in its frames: Re(sum n h[n] e^(-j 2 pi f n) / H(f)).
    double group_delay(const std::vector<double>& h, double f) {
        std::complex<double> num{0.0, 0.0};
        std::complex<double> den{0.0, 0.0};
        for (std::size_t n = 0; n < h.size(); ++n) {
            const double               w = -2.0 * 3.14159265358979323846 * f * static_cast<double>(n);
            const std::complex<double> e{std::cos(w), std::sin(w)};
            num += static_cast<double>(n) * h[n] * e;
            den += h[n] * e;
        }
        return (num / den).real();
    }

    /// Over the passband the near-linear delay strays from 3 K high-rate frames by no more than
    /// the stage's deviation, and somewhere reaches it within a part in a hundred.
    template <typename Profile, std::uint32_t Divisor>
    double delay_is_within_the_deviation() {
        using stage                      = catenae::iir_up3<double, 1, Profile, Divisor, iir_phase::near_linear>;
        const std::vector<double>    h   = response<Profile, Divisor, iir_phase::near_linear>();
        const catenae::stage_latency l   = stage{}.latency();
        const int                    pts = k_grid / 8;
        double                       far = 0.0;
        for (int g = 0; g <= pts; ++g) {
            const double f = f_pass_of<Profile, Divisor> * static_cast<double>(g) / static_cast<double>(pts);
            far            = std::max(far, std::fabs(group_delay(h, f) - static_cast<double>(l.nominal)));
        }
        EXPECT_LE(far, static_cast<double>(l.deviation) * (1.0 + 1e-6)) << m::profile_name<Profile> << " d" << Divisor;
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_GE(far, static_cast<double>(l.deviation) * 0.99) << m::profile_name<Profile> << " d" << Divisor;
#endif
        return far;
    }

    template <typename Profile>
    void profile_delays_are_within_their_deviations() {
        const double d1 = delay_is_within_the_deviation<Profile, 1>();
        const double d2 = delay_is_within_the_deviation<Profile, 2>();
        const double d4 = delay_is_within_the_deviation<Profile, 4>();
        const double d8 = delay_is_within_the_deviation<Profile, 8>();
        std::printf("[ measured ] near-linear %s: over the passband the delay strays %.4f, %.4f, %.4f and %.4f "
                    "high-rate frames from 3 K at divisors 1, 2, 4 and 8\n",
                    m::profile_name<Profile>, d1, d2, d4, d8);
    }

    // @relation(CAT-IIR-THIRDBAND-002, scope=function)
    TEST(iir_thirdband_quality, ANearLinearDelayStaysWithinItsDeviationOverThePassband) {
        profile_delays_are_within_their_deviations<catenae::super_economy>();
        profile_delays_are_within_their_deviations<catenae::economy>();
        profile_delays_are_within_their_deviations<catenae::balanced>();
        profile_delays_are_within_their_deviations<catenae::transparent>();
    }

    // ---- The two limits ------------------------------------------------------------------------

    /// |H| at 1/6 of the higher rate and at its Nyquist, from the impulse response: 2/3 and 1/3.
    /// At both z^3 = -1, where every first-order section is -1 whatever its coefficient, a
    /// second-order one 1 and a frame of delay -1, so the three paths are signs and the sum is
    /// theirs alone; the near-linear rows are those whose signs give these two values (their
    /// generator refuses the others). Returns the larger error.
    template <typename Profile, std::uint32_t Divisor, iir_phase Phase>
    double limits_error() {
        const std::vector<double> h       = response<Profile, Divisor, Phase>();
        const double              sixth   = std::abs(m::dtft(h, 1.0 / 6.0));
        const double              nyquist = std::abs(m::dtft(h, 0.5));
        EXPECT_NEAR(sixth, 2.0 / 3.0, 1e-12) << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_NEAR(nyquist, 1.0 / 3.0, 1e-12) << m::profile_name<Profile> << " d" << Divisor;
        return std::max(std::fabs(sixth - 2.0 / 3.0), std::fabs(nyquist - 1.0 / 3.0));
    }

    template <typename Profile, iir_phase Phase>
    double profile_limits_error() {
        return std::max({limits_error<Profile, 1, Phase>(), limits_error<Profile, 2, Phase>(),
                         limits_error<Profile, 4, Phase>(), limits_error<Profile, 8, Phase>()});
    }

    template <iir_phase Phase>
    double limits_error_of_every_design() {
        return std::max(
            {profile_limits_error<catenae::super_economy, Phase>(), profile_limits_error<catenae::economy, Phase>(),
             profile_limits_error<catenae::balanced, Phase>(), profile_limits_error<catenae::transparent, Phase>()});
    }

    // @relation(CAT-IIR-THIRDBAND-010, scope=function)
    TEST(iir_thirdband_quality, TheMagnitudeIsTwoThirdsAtASixthAndAThirdAtNyquist) {
        const double worst = std::max(limits_error_of_every_design<iir_phase::nonlinear>(),
                                      limits_error_of_every_design<iir_phase::near_linear>());
        std::printf("[ measured ] |H| at 1/6 and at 1/2 of the higher rate: within %.1e of 2/3 and of 1/3 at every "
                    "design of either variant\n",
                    worst);
    }

    // What the limits let through, at economy and divisor 1 (p = 3/8, so the stopband is 5/24 to
    // 11/24 of the higher rate). 7/16 of the lower rate lies above p: it is 7/48 of the higher
    // rate, between the passband and 1/6, and its two mirrors, 9/48 and 23/48, lie outside the
    // stopband, the second above it. Neither is A down: both fold onto 7/16 decimating, and both
    // are its images interpolating, 34 dB down and not 70. The three levels are one identity, the
    // powers summing to 1.
    // @relation(CAT-IIR-THIRDBAND-010, scope=function)
    TEST(iir_thirdband_quality, OutsideTheStopbandAnAliasOrAnImageIsNotADown) {
        using profile                     = catenae::economy;
        const double              a       = static_cast<double>(profile::attenuation_db);
        const double              f_low   = 7.0 / 16.0; // on the grid of either span
        const double              through = f_low / 3.0;
        const double              below   = (1.0 - f_low) / 3.0;
        const double              above   = (1.0 + f_low) / 3.0;
        const double              edge    = f_pass_of<profile, 1>;
        const std::vector<double> h       = response<profile, 1>();
        ASSERT_GT(through, edge);
        ASSERT_LT(through, 1.0 / 6.0);
        ASSERT_LT(below, 1.0 / 3.0 - edge);
        ASSERT_GT(above, 1.0 / 3.0 + edge);

        m::instance<down<profile, 1>> passes;
        const double   kept    = m::tone_db(passes.run(m::sine<double>(6 * k_span, through, 0.5)), k_span, f_low, 0.5);
        const products p       = products_of<profile, 1>(f_low);
        const double   kept_h  = m::db(std::abs(m::dtft(h, through)));
        const double   below_h = m::db(std::abs(m::dtft(h, below)));
        const double   above_h = m::db(std::abs(m::dtft(h, above)));
        const double   power =
            std::pow(10.0, kept / 10.0) + std::pow(10.0, p.alias_below / 10.0) + std::pow(10.0, p.alias_above / 10.0);
        std::printf("[ measured ] economy d1, at 7/16 of the lower rate: the tone itself passes at %.4f dB; the tone "
                    "at 9/48 of the higher rate folds onto it at %.2f dB and the one at 23/48 at %.2f dB; its "
                    "images are %.2f and %.2f dB; the three powers sum to 1 within %.1e\n",
                    kept, p.alias_below, p.alias_above, p.image_below, p.image_above, std::fabs(power - 1.0));
        EXPECT_GT(p.alias_below, -a) << "between 1/6 and the stopband: not A down";
        EXPECT_GT(p.alias_above, -a) << "above the stopband: not A down";
        EXPECT_NEAR(p.alias_below, -33.68, 0.05);
        EXPECT_NEAR(p.alias_above, -33.69, 0.05);
        // The fits are the response's own values, decimating and interpolating.
        EXPECT_NEAR(kept, kept_h, 0.001);
        EXPECT_NEAR(p.alias_below, below_h, 0.001);
        EXPECT_NEAR(p.alias_above, above_h, 0.001);
        EXPECT_NEAR(p.image_below, below_h, 0.001);
        EXPECT_NEAR(p.image_above, above_h, 0.001);
        EXPECT_NEAR(power, 1.0, 1e-9);
    }

    // ---- Behind the guard band filter ----------------------------------------------------------

    /// What a stage by 3 at divisor 1 folds from the guard band through the guard band filter, in
    /// dB re the tone, at worst over f in [p, 1/2] of the lower rate: two tones fold onto f, at (1
    /// - f) / 3 and (1 + f) / 3 of the higher rate, so each alone, the two as a power sum (D57's
    /// rule) and, beside it, the two as amplitudes that meet in phase.
    struct guard_band_fold {
        double each;
        double together;
        double in_phase;
    };

    /// The filter is in `Form` at the order its card names behind a half-band of the stage's variant
    /// (5, 7, 7 and 7 nonlinear; 7, 7, 7 and 11 near-linear): the Chebyshev II, or the FIR of its
    /// stop edge.
    template <typename Profile, iir_phase Phase, catenae::guard_phase Form>
    guard_band_fold worst_guard_band_fold() {
        constexpr catenae::half_band_kind kind =
            Phase == iir_phase::nonlinear ? catenae::half_band_kind::nonlinear : catenae::half_band_kind::near_linear;
        using filter                = catenae::guard_band<double, 1, kind, Profile, Form>;
        const std::vector<double> h = response<Profile, 1, Phase>();
        const std::vector<double> g =
            m::impulse_response<catenae::chain<filter>>(3 * filter::practical_tail_frames() + 64);
        const double p        = m::passband_of<Profile>;
        double       each     = 0.0;
        double       together = 0.0;
        double       in_phase = 0.0;
        for (int k = 0; k <= k_rule_points; ++k) {
            const double f_low = p + (0.5 - p) * static_cast<double>(k) / static_cast<double>(k_rule_points);
            const double gm    = std::abs(m::dtft(g, f_low));
            const double below = std::abs(m::dtft(h, (1.0 - f_low) / 3.0));
            const double above = std::abs(m::dtft(h, (1.0 + f_low) / 3.0));
            each               = std::max(each, std::max(below, above) * gm);
            together           = std::max(together, std::hypot(below, above) * gm);
            in_phase           = std::max(in_phase, (below + above) * gm);
        }
        return {m::db(each), m::db(together), m::db(in_phase)};
    }

    template <typename Profile>
    void guard_band_orders_hold() {
        using form                   = catenae::guard_phase;
        const double          half_a = static_cast<double>(Profile::attenuation_db) / 2.0;
        const guard_band_fold nl     = worst_guard_band_fold<Profile, iir_phase::nonlinear, form::nonlinear>();
        const guard_band_fold nr     = worst_guard_band_fold<Profile, iir_phase::near_linear, form::nonlinear>();
        const guard_band_fold fl     = worst_guard_band_fold<Profile, iir_phase::nonlinear, form::linear>();
        const guard_band_fold fr     = worst_guard_band_fold<Profile, iir_phase::near_linear, form::linear>();
        std::printf("[ measured ] %s behind the guard band filter, the worst fold from the guard band, each tone's, "
                    "the two as a power sum (the rule: %.0f) and as amplitudes in phase: nonlinear %.2f, %.2f and "
                    "%.2f dB, near-linear %.2f, %.2f and %.2f dB; behind its linear form, the power sum: %.2f and "
                    "%.2f dB\n",
                    m::profile_name<Profile>, -half_a, nl.each, nl.together, nl.in_phase, nr.each, nr.together,
                    nr.in_phase, fl.together, fr.together);
        EXPECT_LE(nl.together, -half_a) << m::profile_name<Profile> << ", nonlinear";
        EXPECT_LE(nr.together, -half_a) << m::profile_name<Profile> << ", near-linear";
        EXPECT_LE(fl.together, -half_a) << m::profile_name<Profile> << ", nonlinear, the linear form";
        EXPECT_LE(fr.together, -half_a) << m::profile_name<Profile> << ", near-linear, the linear form";
    }

    // D57 reuses the guard band filter with no new kind, the rule for a stage that folds two
    // frequencies the power sum of the two at or below -A/2. Its orders, chosen behind the
    // half-bands, hold it behind the stage by 3 in either variant, in either form.
    // @relation(CAT-GUARD-BAND-007, scope=function)
    TEST(iir_thirdband_quality, TheGuardBandFiltersOrdersHoldBehindTheStageBy3) {
        guard_band_orders_hold<catenae::super_economy>();
        guard_band_orders_hold<catenae::economy>();
        guard_band_orders_hold<catenae::balanced>();
        guard_band_orders_hold<catenae::transparent>();
    }

} // namespace
