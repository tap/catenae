/// @file test_iir_thirdband_quality.cpp
/// @brief The recursive third-band's quality, measured on its own output
/// (include/catenae/iir_thirdband.h): each stage's stopband and passband, a tone's two aliases and
/// two images by sine fits, the round trip down and up, and the card's two limits with what they
/// let through.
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
#include "catenae/iir_thirdband.h"
#include "catenae/profile.h"
#include "test_iir_measure.h"

namespace {

    namespace m = catenae_test::iir_measure;

#if defined(CATENAE_TEST_EMULATED)
    constexpr int         k_grid = 96;  // under an emulator in software double: a coarser scan
    constexpr std::size_t k_span = 512; // and a shorter fit
#else
    constexpr int         k_grid = 2048;
    constexpr std::size_t k_span = 2048;
#endif

    template <typename Profile, std::uint32_t Divisor>
    using up = catenae::chain<catenae::iir_up3<double, 1, Profile, Divisor>>;

    template <typename Profile, std::uint32_t Divisor>
    using down = catenae::chain<catenae::iir_down3<double, 1, Profile, Divisor>>;

    /// Down by 3 and up again.
    template <typename Profile, std::uint32_t Divisor>
    using down_and_up =
        catenae::chain<catenae::iir_down3<double, 1, Profile, Divisor>, catenae::iir_up3<double, 1, Profile, Divisor>>;

    /// H at the higher rate from the shipping interpolator: its impulse response is 3 h (the gain
    /// of 3 included), over three practical tails, so what is cut is below double's rounding.
    template <typename Profile, std::uint32_t Divisor>
    std::vector<double> response() {
        using stage           = catenae::iir_up3<double, 1, Profile, Divisor>;
        std::vector<double> h = m::impulse_response<up<Profile, Divisor>>(3 * stage::practical_tail_frames() + 32);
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
    template <typename Profile, std::uint32_t Divisor>
    double stage_meets_its_spec() {
        using design          = typename catenae::iir_up3<double, 1, Profile, Divisor>::design;
        const double       a  = static_cast<double>(Profile::attenuation_db);
        const double       fp = f_pass_of<Profile, Divisor>;
        const band_measure b  = measure_bands(response<Profile, Divisor>(), fp);
        std::printf("[ measured ] %s d%u: stopband %.2f dB, passband %.1e, |H|^2 + |H-|^2 + |H+|^2 - 1 %.1e\n",
                    m::profile_name<Profile>, m::printable(Divisor), b.stopband_db, b.passband_dev, b.complement);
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

    template <typename Profile>
    void profile_meets_its_spec() {
        const double worst = std::max({stage_meets_its_spec<Profile, 1>(), stage_meets_its_spec<Profile, 2>(),
                                       stage_meets_its_spec<Profile, 4>(), stage_meets_its_spec<Profile, 8>()});
        std::printf("[ measured ] %s: the worst stopband of its four divisors %.2f dB\n", m::profile_name<Profile>,
                    worst);
    }

    // Verifies CAT-IIR-THIRDBAND-006.
    TEST(iir_thirdband_quality, EveryStageMeetsItsSpecAtEveryProfileAndDivisor) {
        profile_meets_its_spec<catenae::super_economy>();
        profile_meets_its_spec<catenae::economy>();
        profile_meets_its_spec<catenae::balanced>();
        profile_meets_its_spec<catenae::transparent>();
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
    template <typename Profile, std::uint32_t Divisor>
    products products_of(double f_low) {
        const double below = (1.0 - f_low) / 3.0; // the stopband tones, higher rate
        const double above = (1.0 + f_low) / 3.0;
        products     r{};
        {
            m::instance<down<Profile, Divisor>> lower;
            m::instance<down<Profile, Divisor>> upper;
            r.alias_below = m::tone_db(lower.run(m::sine<double>(6 * k_span, below, 0.5)), k_span, f_low, 0.5);
            r.alias_above = m::tone_db(upper.run(m::sine<double>(6 * k_span, above, 0.5)), k_span, f_low, 0.5);
        }
        {
            m::instance<up<Profile, Divisor>> u;
            const std::vector<double>         y = u.run(m::sine<double>(2 * k_span, f_low, 0.5));
            r.image_below                       = m::tone_db(y, 3 * k_span, below, 0.5);
            r.image_above                       = m::tone_db(y, 3 * k_span, above, 0.5);
        }
        return r;
    }

    /// The tone at t of the stage's passband, on the span's grid.
    template <typename Profile, std::uint32_t Divisor>
    double passband_tone(double t) {
        const double span = static_cast<double>(k_span);
        return std::floor(t * 3.0 * f_pass_of<Profile, Divisor> * span) / span; // cycles per lower-rate frame
    }

    template <typename Profile, std::uint32_t Divisor>
    double aliases_and_images_are_a_down() {
        const double a     = static_cast<double>(Profile::attenuation_db);
        double       worst = -400.0;
        for (const double t : {0.1, 0.5, 0.95}) {
            const products p = products_of<Profile, Divisor>(passband_tone<Profile, Divisor>(t));
            EXPECT_LE(std::max(p.alias_below, p.alias_above), -a)
                << m::profile_name<Profile> << " d" << Divisor << " " << t;
            EXPECT_LE(std::max(p.image_below, p.image_above), -a)
                << m::profile_name<Profile> << " d" << Divisor << " " << t;
            worst = std::max(worst, p.worst());
            if (t > 0.9 && Divisor == 1) {
                std::printf("[ measured ] %s at 0.95 of the edge: alias %.1f / %.1f dB, image %.1f / %.1f dB "
                            "(from below 1/3 / from above)\n",
                            m::profile_name<Profile>, p.alias_below, p.alias_above, p.image_below, p.image_above);
            }
        }
        return worst;
    }

    template <typename Profile>
    void profile_aliases_and_images_are_a_down() {
        const double d1 = aliases_and_images_are_a_down<Profile, 1>();
        const double d2 = aliases_and_images_are_a_down<Profile, 2>();
        const double d4 = aliases_and_images_are_a_down<Profile, 4>();
        const double d8 = aliases_and_images_are_a_down<Profile, 8>();
        std::printf("[ measured ] %s: the worst alias or image of three tones %.1f, %.1f, %.1f and %.1f dB at "
                    "divisors 1, 2, 4 and 8\n",
                    m::profile_name<Profile>, d1, d2, d4, d8);
    }

    // Verifies CAT-IIR-THIRDBAND-006.
    TEST(iir_thirdband_quality, AliasingAndImagingMeasuredBySineFits) {
        profile_aliases_and_images_are_a_down<catenae::super_economy>();
        profile_aliases_and_images_are_a_down<catenae::economy>();
        profile_aliases_and_images_are_a_down<catenae::balanced>();
        profile_aliases_and_images_are_a_down<catenae::transparent>();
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
    template <typename Profile, std::uint32_t Divisor>
    trip round_trip(double t) {
        const double                               f_low = passband_tone<Profile, Divisor>(t);
        const std::size_t                          from  = 9 * k_span;
        m::instance<down_and_up<Profile, Divisor>> c;
        const std::vector<double>                  y = c.run(m::sine<double>(12 * k_span, f_low / 3.0, 0.5));
        return {std::fabs(m::tone_db(y, from, f_low / 3.0, 0.5)),
                std::max(m::tone_db(y, from, (1.0 - f_low) / 3.0, 0.5), m::tone_db(y, from, (1.0 + f_low) / 3.0, 0.5))};
    }

    template <typename Profile>
    trip worst_round_trip() {
        trip worst{0.0, -400.0};
#if defined(CATENAE_TEST_EMULATED)
        for (const double t : {0.3, 0.99}) { // under an emulator, two tones a stage
#else
        for (const double t : {0.05, 0.3, 0.6, 0.9, 0.99}) {
#endif
            for (const trip r : {round_trip<Profile, 1>(t), round_trip<Profile, 2>(t), round_trip<Profile, 4>(t),
                                 round_trip<Profile, 8>(t)}) {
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

    // The stage has no delay path, so a round trip is not removed by a subtraction as the
    // near-linear half-band's is: it is measured by fits. Down by 3 and up again at each divisor,
    // a tone of the passband comes back at its own level, and what the trip adds is its two
    // images, A down.
    // Verifies CAT-IIR-THIRDBAND-006.
    TEST(iir_thirdband_quality, RoundTripKeepsAPassbandToneAndLeavesItsImagesADown) {
        const trip se = worst_round_trip<catenae::super_economy>();
        const trip ec = worst_round_trip<catenae::economy>();
        const trip ba = worst_round_trip<catenae::balanced>();
        const trip tr = worst_round_trip<catenae::transparent>();
        std::printf("[ measured ] the round trip moves a passband tone's level %.1e (super_economy), %.1e "
                    "(economy), %.1e (balanced) and %.1e dB (transparent) at worst\n",
                    se.level_db, ec.level_db, ba.level_db, tr.level_db);
        std::printf("[ measured ] the round trip leaves the tone's images %.1f, %.1f, %.1f and %.1f dB down at "
                    "worst\n",
                    se.image_db, ec.image_db, ba.image_db, tr.image_db);
    }

    // ---- The two limits ------------------------------------------------------------------------

    /// |H| at 1/6 of the higher rate and at its Nyquist, from the impulse response: 2/3 and 1/3.
    /// At both z^3 = -1, where every first-order section is -1 whatever its coefficient, so the
    /// three paths are signs and the sum is theirs alone. Returns the larger error.
    template <typename Profile, std::uint32_t Divisor>
    double limits_error() {
        const std::vector<double> h       = response<Profile, Divisor>();
        const double              sixth   = std::abs(m::dtft(h, 1.0 / 6.0));
        const double              nyquist = std::abs(m::dtft(h, 0.5));
        EXPECT_NEAR(sixth, 2.0 / 3.0, 1e-12) << m::profile_name<Profile> << " d" << Divisor;
        EXPECT_NEAR(nyquist, 1.0 / 3.0, 1e-12) << m::profile_name<Profile> << " d" << Divisor;
        return std::max(std::fabs(sixth - 2.0 / 3.0), std::fabs(nyquist - 1.0 / 3.0));
    }

    template <typename Profile>
    double profile_limits_error() {
        return std::max({limits_error<Profile, 1>(), limits_error<Profile, 2>(), limits_error<Profile, 4>(),
                         limits_error<Profile, 8>()});
    }

    // Verifies CAT-IIR-THIRDBAND-006.
    TEST(iir_thirdband_quality, TheMagnitudeIsTwoThirdsAtASixthAndAThirdAtNyquist) {
        const double worst =
            std::max({profile_limits_error<catenae::super_economy>(), profile_limits_error<catenae::economy>(),
                      profile_limits_error<catenae::balanced>(), profile_limits_error<catenae::transparent>()});
        std::printf("[ measured ] |H| at 1/6 and at 1/2 of the higher rate: within %.1e of 2/3 and of 1/3 at every "
                    "design\n",
                    worst);
    }

    // What the limits let through, at economy and divisor 1 (p = 3/8, so the stopband is 5/24 to
    // 11/24 of the higher rate). 7/16 of the lower rate lies above p: it is 7/48 of the higher
    // rate, between the passband and 1/6, and its two mirrors, 9/48 and 23/48, lie outside the
    // stopband, the second above it. Neither is A down: both fold onto 7/16 decimating, and both
    // are its images interpolating, 34 dB down and not 70. The three levels are one identity, the
    // powers summing to 1.
    // Verifies CAT-IIR-THIRDBAND-006.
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

} // namespace
