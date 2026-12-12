/// @file test_prewhitening.cpp
/// @brief The canceller's prewhitening kernel (include/catenae/detail/prewhitening_kernel.h): the
/// recursion on a known model and on every frame its guards are for, a filter over a stream in
/// hops against the same filter at once, the pitch search, and the warped analysis.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_lpc.cpp at c6ce7a7 (NOTICE.md): each test's name and scene are MuTap's, its
// predictors the kernel's functions as the canceller calls them. MuTap's two tests that a reset
// clears a filter's history are not carried: a filter's history here is the stage's state, which
// its reset writes (CAT-CANCELLER-001's harness), and the kernel keeps none of its own. MuTap's test
// of its predictors' configurations is the design's (test_canceller_design.cpp).

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <random>
#include <vector>

#include <gtest/gtest.h>

#include "cancellers/closed_loop.h"
#include "cancellers/portable_random.h"
#include "catenae/detail/prewhitening_kernel.h"

namespace {

    namespace cn = catenae_test::cancellers;
    namespace cd = catenae::detail;

    template <typename Sample>
    std::vector<Sample> white_noise(std::size_t n, unsigned seed) {
        std::mt19937        gen(seed);
        cn::normal<double>  dist(0.0, 1.0);
        std::vector<Sample> x(n);
        for (Sample& v : x) {
            v = static_cast<Sample>(dist(gen));
        }
        return x;
    }


    double energy(const std::vector<double>& x, std::size_t from = 0) {
        double e = 0.0;
        for (std::size_t i = from; i < x.size(); ++i) {
            e += x[i] * x[i];
        }
        return e;
    }


    double power_db(double x) {
        return 10.0 * std::log10(x);
    }


    /// The plain model of order `order` over n values of x.
    template <typename T>
    std::vector<T> plain_model(const T* x, std::size_t n, std::size_t order, T ridge) {
        std::vector<T> a(order + 1);
        std::vector<T> r(order + 1);
        std::vector<T> scratch(order + 1);
        cd::prewhitening_fit(x, n, order, ridge, a.data(), r.data(), scratch.data());
        return a;
    }


    /// The warped model of order `order` over n values of x.
    template <typename T>
    std::vector<T> warped_model(const T* x, std::size_t n, std::size_t order, T ridge, T warping) {
        std::vector<T> a(order + 1);
        std::vector<T> r(order + 1);
        std::vector<T> scratch(order + 1);
        std::vector<T> first(n);
        std::vector<T> second(n);
        cd::prewhitening_warped_fit(x, n, order, ridge, warping, a.data(), r.data(), scratch.data(), first.data(),
                                    second.data());
        return a;
    }


    /// The speech prewhitening at MuTap's defaults, fitted to a window: its model and its pitch.
    struct speech_model {
        std::vector<double>            a;
        cd::prewhitening_pitch<double> pitch;
    };

    speech_model speech_fit(const double* x, std::size_t n) {
        speech_model        m{plain_model(x, n, 16, 1e-4), {0u, 0.0}};
        std::vector<double> residual(n);
        m.pitch = cd::prewhitening_search(x, n, m.a.data(), 16, residual.data(), 32, 400, 0.3, 0.9);
        return m;
    }


    /// A speech filter's history: the short-term filter's last inputs and the long-term ring.
    struct speech_history {
        std::vector<double> history = std::vector<double>(16, 0.0);
        std::vector<double> ring    = std::vector<double>(400, 0.0);
        std::uint32_t       at      = 0;
    };

    void speech_apply(const speech_model& m, speech_history& h, const double* in, double* out, std::size_t n) {
        cd::prewhitening_filter(m.a.data(), 16, h.history.data(), in, 1, out, n);
        cd::prewhitening_long_term(out, n, m.pitch.lag, m.pitch.gain, h.ring.data(), h.ring.size(), h.at);
    }

    // ------------------------------------------------------------------------------ Levinson

    // x[n] = w[n] - a1 x[n-1] - a2 x[n-2], a stable pair of poles: the recursion finds (1, a1, a2).
    // @relation(CAT-PREWHITENING-KERNEL-001, scope=function)
    TEST(prewhitening_levinson, RecoversKnownAr2) {
        const double              a1 = -1.5;
        const double              a2 = 0.7;
        const std::vector<double> w  = white_noise<double>(16384, 3);
        std::vector<double>       x(w.size(), 0.0);
        for (std::size_t i = 2; i < x.size(); ++i) {
            x[i] = w[i] - a1 * x[i - 1] - a2 * x[i - 2];
        }
        std::vector<double> r(3);
        std::vector<double> a(3);
        std::vector<double> scratch(3);
        cd::prewhitening_autocorrelation(x.data(), x.size(), r.data(), 2);
        const std::size_t achieved =
            cd::prewhitening_levinson(r.data(), std::size_t{2}, a.data(), scratch.data(), 1e-9);
        EXPECT_EQ(achieved, 2u);
        EXPECT_NEAR(a[1], a1, 0.02);
        EXPECT_NEAR(a[2], a2, 0.02);
    }

    // @relation(CAT-PREWHITENING-KERNEL-001, scope=function)
    TEST(prewhitening_levinson, WhiteNoiseGivesNearIdentity) {
        const std::vector<double> x = white_noise<double>(16384, 4);
        std::vector<double>       r(9);
        std::vector<double>       a(9);
        std::vector<double>       scratch(9);
        cd::prewhitening_autocorrelation(x.data(), x.size(), r.data(), 8);
        cd::prewhitening_levinson(r.data(), std::size_t{8}, a.data(), scratch.data(), 1e-9);
        EXPECT_DOUBLE_EQ(a[0], 1.0);
        for (std::size_t j = 1; j <= 8; ++j) {
            EXPECT_LT(std::abs(a[j]), 0.05) << "coefficient " << j;
        }
    }

    // @relation(CAT-PREWHITENING-KERNEL-002, scope=function)
    TEST(prewhitening_levinson, SilenceGivesIdentity) {
        std::vector<double> r(9, 0.0);
        std::vector<double> a(9, 42.0);
        std::vector<double> scratch(9);
        EXPECT_EQ(cd::prewhitening_levinson(r.data(), std::size_t{8}, a.data(), scratch.data(), 1e-4), 0u);
        EXPECT_DOUBLE_EQ(a[0], 1.0);
        for (std::size_t j = 1; j <= 8; ++j) {
            EXPECT_DOUBLE_EQ(a[j], 0.0);
        }
    }

    // @relation(CAT-PREWHITENING-KERNEL-002, scope=function)
    TEST(prewhitening_levinson, GarbageAutocorrelationGivesIdentity) {
        std::vector<double> r(5, 0.0);
        r[0] = std::numeric_limits<double>::quiet_NaN();
        std::vector<double> a(5, 42.0);
        std::vector<double> scratch(5);
        EXPECT_EQ(cd::prewhitening_levinson(r.data(), std::size_t{4}, a.data(), scratch.data(), 1e-4), 0u);
        EXPECT_DOUBLE_EQ(a[0], 1.0);
        EXPECT_DOUBLE_EQ(a[1], 0.0);
    }

    // A frame of DC is as predictable as a signal can be: every guard holds, and the model takes
    // the DC away.
    // @relation(CAT-PREWHITENING-KERNEL-002, scope=function)
    TEST(prewhitening_levinson, DcFrameStaysFiniteAndWhitensDc) {
        const std::vector<double> x(1024, 1.0);
        std::vector<double>       r(9);
        std::vector<double>       a(9);
        std::vector<double>       scratch(9);
        cd::prewhitening_autocorrelation(x.data(), x.size(), r.data(), 8);
        cd::prewhitening_levinson(r.data(), std::size_t{8}, a.data(), scratch.data(), 1e-4);
        double dc_gain = 0.0;
        for (std::size_t j = 0; j <= 8; ++j) {
            ASSERT_TRUE(std::isfinite(a[j])) << "coefficient " << j;
            dc_gain += a[j];
        }
        EXPECT_LT(std::abs(dc_gain), 0.1);
    }

    // A tone is the ill-conditioned case a canceller in a loop lives on, its poles on the unit
    // circle: the ridge keeps each reflection coefficient inside it, and the model still whitens
    // the tone deeply, at order 8 and at 32.
    // @relation(CAT-PREWHITENING-KERNEL-002, scope=function)
    TEST(prewhitening_levinson, PureToneIsWhitenedSafely) {
        for (const std::size_t order : {std::size_t{8}, std::size_t{32}}) {
            std::vector<double> x(2048);
            for (std::size_t i = 0; i < x.size(); ++i) {
                x[i] = std::sin(0.093 * 2.0 * cn::loop_pi * static_cast<double>(i));
            }
            std::vector<double> r(order + 1);
            std::vector<double> a(order + 1);
            std::vector<double> scratch(order + 1);
            cd::prewhitening_autocorrelation(x.data(), x.size(), r.data(), order);
            cd::prewhitening_levinson(r.data(), order, a.data(), scratch.data(), 1e-4);
            std::vector<double> res(x.size(), 0.0);
            for (std::size_t i = order; i < x.size(); ++i) {
                double acc = 0.0;
                for (std::size_t j = 0; j <= order; ++j) {
                    ASSERT_TRUE(std::isfinite(a[j])) << "order " << order << " coefficient " << j;
                    acc += a[j] * x[i - j];
                }
                res[i] = acc;
            }
            EXPECT_GT(power_db(energy(x, order) / energy(res, order)), 25.0) << "order " << order;
        }
    }

    // The ridge is a floor of noise: a larger one caps the prediction's gain lower.
    // @relation(CAT-PREWHITENING-KERNEL-002, scope=function)
    TEST(prewhitening_levinson, RidgeCapsPredictionGain) {
        std::vector<double> x(2048);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = std::sin(0.093 * 2.0 * cn::loop_pi * static_cast<double>(i));
        }
        auto whitening_gain = [&](double ridge) {
            std::vector<double> r(9);
            std::vector<double> a(9);
            std::vector<double> scratch(9);
            cd::prewhitening_autocorrelation(x.data(), x.size(), r.data(), 8);
            cd::prewhitening_levinson(r.data(), std::size_t{8}, a.data(), scratch.data(), ridge);
            std::vector<double> res(x.size(), 0.0);
            for (std::size_t i = 8; i < x.size(); ++i) {
                double acc = 0.0;
                for (std::size_t j = 0; j <= 8; ++j) {
                    acc += a[j] * x[i - j];
                }
                res[i] = acc;
            }
            return power_db(energy(x, 8) / energy(res, 8));
        };
        EXPECT_GT(whitening_gain(1e-6), whitening_gain(1e-2) + 10.0);
    }

    // ------------------------------------------------------------------------- the plain filter

    // A filter over a stream split into calls, its history carried, is the filter over it at once,
    // in calls of 7 that cross its history's length.
    // @relation(CAT-PREWHITENING-KERNEL-003, scope=function)
    TEST(prewhitening_filter, BlockwiseApplyMatchesOneShot) {
        std::vector<double> x = white_noise<double>(1024, 5);
        for (std::size_t i = 1; i < x.size(); ++i) {
            x[i] += 0.8 * x[i - 1];
        }
        const std::vector<double> a = plain_model(x.data(), x.size(), 16, 1e-4);
        std::vector<double>       one_history(16, 0.0);
        std::vector<double>       one(x.size());
        cd::prewhitening_filter(a.data(), 16, one_history.data(), x.data(), 1, one.data(), x.size());
        std::vector<double> blk_history(16, 0.0);
        std::vector<double> blk(x.size());
        for (std::size_t pos = 0; pos < x.size();) {
            const std::size_t n = std::min<std::size_t>(7, x.size() - pos);
            cd::prewhitening_filter(a.data(), 16, blk_history.data(), &x[pos], 1, &blk[pos], n);
            pos += n;
        }
        for (std::size_t i = 0; i < x.size(); ++i) {
            ASSERT_DOUBLE_EQ(blk[i], one[i]) << "sample " << i;
        }
    }

    // --------------------------------------------------------------------- the pitch search

    // @relation(CAT-PREWHITENING-KERNEL-004, scope=function)
    TEST(prewhitening_search, FindsPitchOnVoicedMaterial) {
        const std::vector<double> v = cn::voiced_near_end<double>(4096, 7, 160);
        const speech_model        m = speech_fit(&v[2048], 1024);
        EXPECT_EQ(m.pitch.lag, 160u);
        EXPECT_NEAR(m.pitch.gain, 0.9, 1e-6) << "the largest gain";
    }

    // A tone's short-term residual is noise, and so is noise's: no pitch.
    // @relation(CAT-PREWHITENING-KERNEL-004, scope=function)
    TEST(prewhitening_search, PitchStaysOffOnUnvoicedMaterial) {
        const std::vector<double> t = cn::tonal_near_end<double>(4096, 7);
        EXPECT_EQ(speech_fit(&t[2048], 1024).pitch.lag, 0u);
        const std::vector<double> w = white_noise<double>(4096, 8);
        EXPECT_EQ(speech_fit(&w[2048], 1024).pitch.lag, 0u);
    }

    // On voiced material the two stages whiten far deeper than the short-term one alone. MuTap
    // measured about 49 dB against 29.
    // @relation(CAT-PREWHITENING-KERNEL-004, scope=function)
    TEST(prewhitening_search, CascadeBeatsShortTermAloneOnVoiced) {
        const std::vector<double> v = cn::voiced_near_end<double>(4096, 7, 160);
        const speech_model        m = speech_fit(&v[2048], 1024);
        speech_history            h;
        std::vector<double>       cascade(1024);
        speech_apply(m, h, &v[3072], cascade.data(), 1024);
        std::vector<double> short_history(16, 0.0);
        std::vector<double> short_term(1024);
        cd::prewhitening_filter(m.a.data(), 16, short_history.data(), &v[3072], 1, short_term.data(), 1024);
        const std::vector<double> in(v.begin() + 3072, v.begin() + 4096);
        const double              cascade_db = power_db(energy(in, 512) / energy(cascade, 512));
        const double              short_db   = power_db(energy(in, 512) / energy(short_term, 512));
        std::printf("[ prewhitening ] voiced: the cascade whitens by %.2f dB, the short-term stage by %.2f dB\n",
                    cascade_db, short_db);
        EXPECT_GT(cascade_db, 40.0);
        EXPECT_GT(cascade_db, short_db + 10.0);
    }

    // The two stages over a stream split into calls of 13 are the two at once.
    // @relation(CAT-PREWHITENING-KERNEL-003, scope=function)
    TEST(prewhitening_search, BlockwiseApplyMatchesOneShot) {
        const std::vector<double> v = cn::voiced_near_end<double>(2048, 9, 160);
        const speech_model        m = speech_fit(v.data(), 1024);
        speech_history            one_history;
        std::vector<double>       one(v.size());
        speech_apply(m, one_history, v.data(), one.data(), v.size());
        speech_history      blk_history;
        std::vector<double> blk(v.size());
        for (std::size_t pos = 0; pos < v.size();) {
            const std::size_t n = std::min<std::size_t>(13, v.size() - pos);
            speech_apply(m, blk_history, &v[pos], &blk[pos], n);
            pos += n;
        }
        for (std::size_t i = 0; i < v.size(); ++i) {
            ASSERT_DOUBLE_EQ(blk[i], one[i]) << "sample " << i;
        }
    }

    // ------------------------------------------------------------------------- the warped model

    // At a warping of 0 the warped model is the plain one: algebraically, not bit for bit, the two
    // walking different arithmetic, within 1e-9.
    // @relation(CAT-PREWHITENING-KERNEL-005, scope=function)
    TEST(prewhitening_warped, LambdaZeroMatchesPlain) {
        const std::vector<double> v      = cn::music_near_end<double>(4096, 7);
        const std::vector<double> plain  = plain_model(&v[2048], 1024, 16, 1e-4);
        const std::vector<double> warped = warped_model(&v[2048], 1024, 16, 1e-4, 0.0);
        for (std::size_t j = 0; j <= 16; ++j) {
            EXPECT_NEAR(plain[j], warped[j], 1e-9) << "coefficient " << j;
        }
        std::vector<double> plain_history(16, 0.0);
        std::vector<double> sections(16, 0.0);
        std::vector<double> pout(512);
        std::vector<double> wout(512);
        cd::prewhitening_filter(plain.data(), 16, plain_history.data(), &v[3072], 1, pout.data(), 512);
        cd::prewhitening_warped_filter(warped.data(), 16, 0.0, sections.data(), &v[3072], 1, wout.data(), 512);
        for (std::size_t i = 0; i < 512; ++i) {
            ASSERT_NEAR(pout[i], wout[i], 1e-9) << "sample " << i;
        }
    }

    // @relation(CAT-PREWHITENING-KERNEL-003, scope=function)
    TEST(prewhitening_warped, BlockwiseApplyMatchesOneShot) {
        const std::vector<double> v = cn::music_near_end<double>(2048, 9);
        const std::vector<double> a = warped_model(v.data(), 1024, 16, 1e-4, 0.5);
        std::vector<double>       one_sections(16, 0.0);
        std::vector<double>       one(v.size());
        cd::prewhitening_warped_filter(a.data(), 16, 0.5, one_sections.data(), v.data(), 1, one.data(), v.size());
        std::vector<double> blk_sections(16, 0.0);
        std::vector<double> blk(v.size());
        for (std::size_t pos = 0; pos < v.size();) {
            const std::size_t n = std::min<std::size_t>(13, v.size() - pos);
            cd::prewhitening_warped_filter(a.data(), 16, 0.5, blk_sections.data(), &v[pos], 1, &blk[pos], n);
            pos += n;
        }
        for (std::size_t i = 0; i < v.size(); ++i) {
            ASSERT_DOUBLE_EQ(blk[i], one[i]) << "sample " << i;
        }
    }

    // A silent or a non-finite window gives the identity, which passes its input through.
    // @relation(CAT-PREWHITENING-KERNEL-002, scope=function)
    TEST(prewhitening_warped, DegenerateFramesGiveIdentity) {
        const std::vector<double> silence(1024, 0.0);
        const std::vector<double> quiet = warped_model(silence.data(), silence.size(), 16, 1e-4, 0.5);
        for (std::size_t j = 1; j <= 16; ++j) {
            EXPECT_DOUBLE_EQ(quiet[j], 0.0);
        }
        const std::vector<double> garbage(1024, std::numeric_limits<double>::quiet_NaN());
        const std::vector<double> a = warped_model(garbage.data(), garbage.size(), 16, 1e-4, 0.5);
        for (std::size_t j = 1; j <= 16; ++j) {
            EXPECT_DOUBLE_EQ(a[j], 0.0);
        }
        const std::vector<double> x = white_noise<double>(256, 3);
        std::vector<double>       sections(16, 0.0);
        std::vector<double>       out(x.size());
        cd::prewhitening_warped_filter(a.data(), 16, 0.5, sections.data(), x.data(), 1, out.data(), x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            ASSERT_DOUBLE_EQ(out[i], x[i]) << "sample " << i;
        }
    }

    // The float model tracks the double one on the same window, loosely by design: a model of
    // order 16 on a spectrum of lines is the ill-conditioned case the ridge is for, and float
    // through 16 chained sections moves a coefficient by about 0.5 %.
    // @relation(CAT-PREWHITENING-KERNEL-005, scope=function)
    TEST(prewhitening_warped, FloatTracksDouble) {
        const std::vector<double> vd = cn::music_near_end<double>(4096, 7);
        const std::vector<float>  vf = cn::music_near_end<float>(4096, 7); // vd's values, each by a cast
        const std::vector<double> wd = warped_model(&vd[2048], 1024, 16, 1e-4, 0.5);
        const std::vector<float>  wf = warped_model(&vf[2048], 1024, 16, 1e-4F, 0.5F);
        for (std::size_t j = 0; j <= 16; ++j) {
            EXPECT_NEAR(static_cast<double>(wf[j]), wd[j], 1e-2) << "coefficient " << j;
        }
    }

} // namespace
