/// @file test_itu_signals.cpp
/// @brief The ITU rows' signals and meters (tests/support/cancellers/itu_signals.h and itu_levels.h):
/// P.501's composite source, its AM-FM pairs and noise fields, the rates the rows run at, and the
/// meters that read them.
//
// Copyright 2026 Timothy Place
//
// Carried from MuTap's tests/test_itu_signals.cpp at c6ce7a7 (NOTICE.md): the rows' signals must
// have the properties P.501 publishes and the meters must read known signals right, or no number
// the suppressor's rows print can be trusted. Each test prints what it measured; MuTap's figures
// are quoted beside its bounds. The CSS at 48 and 16 kHz is converted a period at a time, as the
// rows run it (test_canceller.cpp states how far it stands from the whole stream's conversion). The
// tests run on the hosted legs, as the rows do.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/itu_chain.h"
#include "cancellers/itu_levels.h"
#include "cancellers/itu_signals.h"
#include "rooms/rir_cabin.h"

#if CATENAE_TEST_ITU_ROWS

namespace {

    namespace itu = catenae_test::cancellers::itu;

    double power_db(double p) {
        return 10.0 * std::log10(p);
    }

    double amplitude_db(double a) {
        return 20.0 * std::log10(a);
    }

    std::vector<double> sine(double f, double fs, std::size_t n) {
        std::vector<double> s(n);
        for (std::size_t i = 0; i < n; ++i) {
            s[i] = std::sin(2.0 * itu::pi * f * static_cast<double>(i) / fs);
        }
        return s;
    }


    // ------------------------------------------------------------------------------ the CSS

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_css, SingleTalkStructureIsSpecExact) {
        itu::css_config cfg;
        cfg.periods    = 4;
        const auto css = itu::make_css(cfg);
        ASSERT_EQ(css.size(), 4U * 15435U) << "350 ms at 44.1 kHz";
        const double vr = itu::rms_of(css.data(), 2144);
        const double pr = itu::rms_of(css.data() + 2144, 8820);
        std::printf("[ itu css ] voiced over noise %.4f dB\n", amplitude_db(vr / pr));
        EXPECT_NEAR(amplitude_db(vr / pr), 0.0, 0.05) << "MuTap measured 0.003 dB";
        EXPECT_EQ(itu::rms_of(css.data() + 10964, 4471), 0.0);
        for (std::size_t i = 0; i < 2144; ++i) {
            ASSERT_EQ(css[i], -css[15435 + i]) << "each period inverts the last";
        }
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_css, NoiseSegmentCrestAndFlatness) {
        const auto                css   = itu::make_css({});
        const double              crest = itu::crest_factor_db(css.data() + 2144, 8820);
        const std::vector<double> b(css.begin() + 2144, css.begin() + 2144 + 8192);
        const std::vector<double> p    = itu::power_spectrum(b, 8192);
        double                    sum  = 0.0;
        double                    sum2 = 0.0;
        int                       n    = 0;
        for (std::size_t k = 16; k < 3700; ++k) {
            const double d = power_db(p[k]);
            sum += d;
            sum2 += d * d;
            ++n;
        }
        const double mean   = sum / n;
        const double spread = std::sqrt(std::max(0.0, sum2 / n - mean * mean));
        std::printf("[ itu css ] noise crest %.2f dB, its bins' spread %.4f dB\n", crest, spread);
        EXPECT_NEAR(crest, 11.0, 1.0) << "P.501: 11 +- 1 dB; MuTap measured 10.97";
        EXPECT_LT(spread, 0.1) << "flat by construction";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_css, DoubleTalkStructureAndCrest) {
        itu::css_config cfg;
        cfg.kind       = itu::css_kind::double_talk;
        cfg.periods    = 4;
        const auto css = itu::make_css(cfg);
        ASSERT_EQ(css.size(), 4U * 17640U) << "400 ms at 44.1 kHz";
        const double crest = itu::crest_factor_db(css.data() + 3206, 8820);
        std::printf("[ itu css ] double talk's noise crest %.2f dB\n", crest);
        EXPECT_NEAR(crest, 12.0, 1.0) << "P.501: 12 +- 1 dB; MuTap measured 12.09";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_css, LevelCalibrationIsExact) {
        auto css = itu::make_css({});
        itu::set_level_dbm0(css, -16.0);
        EXPECT_NEAR(itu::rms_to_dbm0(itu::rms_of(css.data(), css.size())), -16.0, 0.01);
        // G.168's corrections for the active part are the segments' own ratios.
        EXPECT_NEAR(10.0 * std::log10(15435.0 / 10964.0), 1.485, 0.01);
        EXPECT_NEAR(10.0 * std::log10(17640.0 / 12026.0), 1.664, 0.01);
    }


    // ------------------------------------------------------------------------------ the meters

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_levels, AWeightingSpotGains) {
        const itu::a_weighting aw(itu::css_rate);
        const auto             db = [&](double f) { return amplitude_db(aw.magnitude_at(f, itu::css_rate)); };
        std::printf("[ itu levels ] A-weighting %.2f, %.3f and %.2f dB at 100 Hz, 1 and 10 kHz\n", db(100.0),
                    db(1000.0), db(10000.0));
        EXPECT_NEAR(db(100.0), -19.1, 0.5) << "MuTap measured -19.18";
        EXPECT_NEAR(db(1000.0), 0.0, 0.05);
        EXPECT_NEAR(db(10000.0), -2.5, 2.0) << "the bilinear map's residual; MuTap measured -1.76";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_levels, ActiveSpeechLevelMeter) {
        // Bursts of 0.5 s and silences of 2 s: P.56's activity is the burst, its 200 ms hangover and
        // the envelope's tail over the period.
        std::vector<double> x;
        for (int b = 0; b < 4; ++b) {
            for (std::size_t i = 0; i < static_cast<std::size_t>(0.5 * itu::css_rate); ++i) {
                x.push_back(static_cast<double>(itu::css_voiced_st[i % 134]) / 3000.0);
            }
            x.insert(x.end(), static_cast<std::size_t>(2.0 * itu::css_rate), 0.0);
        }
        double       act = 0.0;
        const double asl = itu::active_speech_level_dbm0(x, itu::css_rate, &act);
        const double tot = itu::rms_to_dbm0(itu::rms_of(x.data(), x.size()));
        auto         css = itu::make_css({});
        itu::set_level_dbm0(css, -16.0);
        double       css_act = 0.0;
        const double css_asl = itu::active_speech_level_dbm0(css, itu::css_rate, &css_act);
        std::printf("[ itu levels ] P.56: bursts' activity %.3f, level over the total %.3f dB; the CSS's %.3f at "
                    "%.2f dBm0\n",
                    act, asl - tot, css_act, css_asl);
        EXPECT_NEAR(act, 0.312, 0.05) << "MuTap measured 0.312";
        EXPECT_NEAR(asl - tot, power_db(1.0 / act), 0.1) << "the definition's own";
        EXPECT_GT(css_act, 0.9) << "the CSS's pause sits inside the hangover";
        EXPECT_NEAR(css_asl, -16.0, 0.5) << "MuTap measured -15.93 dBm0";
    }


    // ------------------------------------------------------------------------------ the signals

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_signals, NarrowbandLimiterMeetsMask) {
        const auto probe = [](double f) {
            const std::vector<double> s = sine(f, itu::css_rate, static_cast<std::size_t>(itu::css_rate));
            const std::vector<double> y = itu::band_limit(s, itu::bandwidth::narrowband);
            return amplitude_db(itu::rms_of(y.data() + 8000, y.size() - 16000)
                                / itu::rms_of(s.data() + 8000, s.size() - 16000));
        };
        const double at_3k4 = probe(3400.0);
        const double at_4k  = probe(4000.0);
        const double at_5k  = probe(5000.0);
        std::printf("[ itu signals ] narrowband limiter %.2f, %.1f and %.1f dB at 3.4, 4 and 5 kHz\n", at_3k4, at_4k,
                    at_5k);
        EXPECT_GT(at_3k4, -1.0) << "MuTap measured 0.0 dB";
        EXPECT_LT(at_4k, -70.0) << "P.501 table 7-7's cutoff; MuTap measured -85.2 dB";
        EXPECT_LT(at_5k, -80.0) << "MuTap measured -106.5 dB";
    }

    // What the double-talk rows stand on: the send and receive plans are orthogonal under P.501's own
    // comb analysis, at its exact band edges (a guard of 8 Hz reaches across the plans' 10 Hz gaps).
    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_signals, AmFmPlansAreOrthogonal) {
        const auto   sp    = itu::amfm_send_plan();
        const auto   rp    = itu::amfm_receive_plan();
        const auto   snd   = itu::make_amfm(sp, static_cast<std::size_t>(4 * itu::css_rate));
        const double own   = itu::comb_band_level_db(snd, sp);
        const double cross = itu::comb_band_level_db(snd, rp);
        std::printf("[ itu signals ] AM-FM separation %.1f dB\n", own - cross);
        EXPECT_GT(own - cross, 60.0) << "MuTap measured 94.3 dB";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_signals, NoiseFieldsHaveTheirSpectra) {
        const auto octave_db = [](const std::vector<double>& x, double f0, double f1) {
            constexpr std::size_t     n_fft = 65536;
            const std::vector<double> p     = itu::power_spectrum(x, n_fft);
            double                    acc   = 0.0;
            for (auto k = static_cast<std::size_t>(f0 * n_fft / itu::css_rate);
                 k < static_cast<std::size_t>(f1 * n_fft / itu::css_rate); ++k) {
                acc += p[k];
            }
            return power_db(acc);
        };
        const auto   hoth  = itu::make_hoth_noise(static_cast<std::size_t>(4 * itu::css_rate), 7);
        const double h_lo  = octave_db(hoth, 100.0, 200.0);
        const double h_mid = octave_db(hoth, 800.0, 1600.0);
        const double h_hi  = octave_db(hoth, 4000.0, 8000.0);
        const auto   drv   = itu::make_driving_noise(static_cast<std::size_t>(4 * itu::css_rate), 7);
        const double lf    = octave_db(drv, 60.0, 120.0) - octave_db(drv, 4000.0, 8000.0);
        std::printf("[ itu signals ] Hoth falls %.1f dB from 100-200 Hz to 4-8 kHz; driving noise %.1f dB\n",
                    h_lo - h_hi, lf);
        EXPECT_GT(h_lo, h_mid);
        EXPECT_GT(h_mid, h_hi);
        EXPECT_NEAR(h_lo - h_hi, 18.1, 4.0) << "MuTap measured 18.0 dB";
        EXPECT_GT(lf, 20.0) << "MuTap measured 27.6 dB";
    }

    // The cabin is the rows' automotive path; G.167 5.2.3.1 gives a car's as about 60 ms.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_signals, CabinReverbTime) {
        const float*        r = catenae_test::rooms::cabin;
        const std::size_t   n = catenae_test::rooms::cabin_taps;
        std::vector<double> edc(n);
        double              acc = 0.0;
        for (std::size_t i = n; i-- > 0;) {
            acc += static_cast<double>(r[i]) * static_cast<double>(r[i]);
            edc[i] = acc;
        }
        double t5  = 0.0;
        double t35 = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double d = power_db(edc[i] / edc[0]);
            if (t5 <= 0.0 && d <= -5.0) {
                t5 = static_cast<double>(i) / 48000.0;
            }
            if (t35 <= 0.0 && d <= -35.0) {
                t35 = static_cast<double>(i) / 48000.0;
                break;
            }
        }
        const double rt60_ms = 2.0 * (t35 - t5) * 1000.0;
        std::printf("[ itu signals ] the cabin's T60 %.1f ms\n", rt60_ms);
        EXPECT_GT(rt60_ms, 50.0) << "MuTap measured 66.6 ms";
        EXPECT_LT(rt60_ms, 80.0) << "MuTap measured 66.6 ms";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_signals, ActivationSequenceGeometry) {
        std::vector<std::size_t> starts;
        const auto               seq = itu::make_activation_sequence(5, -40.0, &starts);
        ASSERT_EQ(starts.size(), 5U);
        EXPECT_EQ(starts[1] - starts[0], static_cast<std::size_t>(itu::css_rate))
            << "a token of 500 ms, a pause of 500";
        const auto   tn = static_cast<std::size_t>(0.5 * itu::css_rate);
        const double l0 = amplitude_db(itu::rms_of(seq.data() + starts[0], tn));
        const double l4 = amplitude_db(itu::rms_of(seq.data() + starts[4], tn));
        EXPECT_NEAR(l4 - l0, 4.0, 0.01) << "1 dB a step";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_signals, MovingReflectorPathStaysSane) {
        itu::moving_reflector mr;
        mr.base.assign(256, 0.0);
        mr.base[32] = 1.0;
        std::vector<double> path;
        double              tap_min = 1e9;
        double              tap_max = -1e9;
        for (int step = 0; step < 80; ++step) {
            mr.fill(0.05 * step, path);
            ASSERT_EQ(path.size(), mr.base.size());
            EXPECT_EQ(path[32], 1.0) << "the base path untouched";
            double extra = 0.0;
            for (std::size_t i = 0; i < path.size(); ++i) {
                if (i != 32) {
                    extra += path[i];
                }
            }
            tap_min = std::min(tap_min, extra);
            tap_max = std::max(tap_max, extra);
        }
        EXPECT_NEAR(tap_max, mr.tap_gain, 0.01) << "the reflector reaches its full strength";
        EXPECT_LT(tap_min, 0.01) << "and vanishes at the rotation's nulls";
    }


    // ------------------------------------------------------------------------------ the rates

    // P.501's note 2 asks a converter's passband for 0.2 dB and its aliases for 60 dB down.
    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_rates, ResamplerMeetsNote2) {
        const auto through = [](double f, double fs_out) {
            const auto   x   = sine(f, 44100.0, 44100);
            const auto   y   = itu::resample(x, 44100.0, fs_out);
            const double in  = itu::rms_of(x.data() + 4000, x.size() - 8000);
            const double out = itu::rms_of(y.data() + 2000, y.size() - 4000);
            return amplitude_db(out / in);
        };
        double ripple = 0.0;
        for (const double f : {100.0, 1000.0, 6800.0, 19000.0}) {
            const double g = through(f, 48000.0);
            ripple         = std::max(ripple, std::abs(g));
            EXPECT_NEAR(g, 0.0, 0.2) << f << " Hz";
        }
        for (const double f : {100.0, 1000.0, 7400.0}) {
            const double g = through(f, 16000.0);
            ripple         = std::max(ripple, std::abs(g));
            EXPECT_NEAR(g, 0.0, 0.2) << f << " Hz";
        }
        const double at_10k = through(10000.0, 16000.0);
        const double at_12k = through(12000.0, 16000.0);
        std::printf("[ itu rates ] the converter's ripple %.3f dB; aliases %.1f and %.1f dB\n", ripple, at_10k, at_12k);
        EXPECT_LT(at_10k, -60.0) << "MuTap measured -101.6 dB";
        EXPECT_LT(at_12k, -60.0) << "MuTap measured -102.1 dB";
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_rates, CssIsSampleExactAtRequiredRates) {
        for (const double fs : {48000.0, 16000.0}) {
            itu::css_config cfg;
            cfg.periods    = 4;
            const auto css = itu::make_css_at(cfg, fs);
            ASSERT_EQ(css.size(), 4U * static_cast<std::size_t>(0.35 * fs)) << fs;
            const auto   v_n   = static_cast<std::size_t>(2144.0 * fs / 44100.0);
            const auto   p_n   = static_cast<std::size_t>(8820.0 * fs / 44100.0);
            const double crest = itu::crest_factor_db(css.data() + v_n, p_n);
            std::printf("[ itu rates ] %.0f Hz: the noise's crest %.2f dB\n", fs, crest);
            EXPECT_NEAR(crest, 11.0, 1.0) << fs << " Hz; MuTap measured 11.86 and 11.44";
            cfg.kind      = itu::css_kind::double_talk;
            const auto dt = itu::make_css_at(cfg, fs);
            ASSERT_EQ(dt.size(), 4U * static_cast<std::size_t>(0.4 * fs)) << fs;
        }
    }

    // @relation(CAT-RESIDUAL-SUPPRESSOR-013, scope=function)
    TEST(itu_rates, AmFmOrthogonalityHoldsAtRequiredRates) {
        const auto sp = itu::amfm_send_plan();
        const auto rp = itu::amfm_receive_plan();
        for (const double fs : {48000.0, 16000.0}) {
            const auto   snd = itu::make_amfm(sp, static_cast<std::size_t>(4 * fs), fs);
            const double own = itu::comb_band_level_db(snd, sp, 0.0, fs);
            const double xr  = itu::comb_band_level_db(snd, rp, 0.0, fs);
            std::printf("[ itu rates ] %.0f Hz: AM-FM separation %.1f dB\n", fs, own - xr);
            EXPECT_GT(own - xr, 60.0) << fs << " Hz; MuTap measured 94.0 and 92.6 dB";
        }
    }

} // namespace

#endif
