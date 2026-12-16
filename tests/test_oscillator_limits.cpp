/// @file test_oscillator_limits.cpp
/// @brief oscillator's limits (include/catenae/oscillator.h): the droop, the lines a saw leaves,
/// a synced sine's restart, the chain at twice the rate, and a synced oscillator that follows a
/// phasor.
//
// Copyright 2026 Timothy Place
//
// The spectra are of a signal periodic in 65,536 frames, a saw of k cycles in that many frames,
// k odd, so each line of the shape's own series falls on a bin of its own and none leaks: an
// unwindowed transform reads each exactly. The transform is the battery's own, radix 2 in double
// over twiddles each taken from std::cos and std::sin. Its tests are the hosted legs', a
// transform of 65,536 complex values being a megabyte; the emulated legs run the restarts and the
// following.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/chain.h"
#include "catenae/emit.h"
#include "catenae/iir_halfband.h"
#include "catenae/oscillator.h"
#include "catenae/phasor.h"
#include "catenae/resample.h"
#include "oscillator_support.h"

namespace {

    using catenae::oscillator_control;
    using catenae::oscillator_shape;
    using oscillator_test::run;

    template <typename S>
    class oscillator_limits : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(oscillator_limits, formats, );

    template <typename S>
    using design = catenae::oscillator_design<S>;

    constexpr double k_pi = 3.14159265358979323846;

    /// The format's rounding of a sample, of the amplitude.
    template <typename S>
    constexpr double rounding = sizeof(S) == sizeof(float) ? 6.0e-7 : 2.0e-15;

    /// The formats' names, for what the battery prints.
    template <typename S>
    const char* name_of() {
        return sizeof(S) == sizeof(float) ? "float" : "double";
    }

    /// A deterministic uniform value on [0, 1).
    struct uniform {
        std::uint32_t s;

        double operator()() {
            s ^= s << 13;
            s ^= s >> 17;
            s ^= s << 5;
            return static_cast<double>(s) / 4294967296.0;
        }
    };

#if !defined(CATENAE_TEST_EMULATED)
    double db(double x) {
        return 20.0 * std::log10(std::max(x, 1e-300));
    }


    /// The frames of a measured period, at the rate the spectrum is read at.
    constexpr std::size_t k_period = 65536;

    /// The bins of `k_period` frames at 48 kHz the lines are read at: 110.6, 440.2, 1760.0,
    /// 3520.8 and 7040.8 Hz.
    constexpr std::array<long, 5> k_tones{151, 601, 2403, 4807, 9613};

    /// The magnitude of each bin of a real signal of `k_period` frames, as a line's peak: |X| 2 / N.
    std::vector<double> magnitudes(const std::vector<double>& y) {
        const std::size_t                 n = y.size();
        std::vector<std::complex<double>> x(n);
        for (std::size_t i = 0, j = 0; i < n; ++i) {
            x[j]            = y[i];
            std::size_t bit = n >> 1;
            for (; (j & bit) != 0; bit >>= 1) {
                j ^= bit;
            }
            j |= bit;
        }
        for (std::size_t len = 2; len <= n; len <<= 1) {
            const std::size_t                 half = len / 2;
            std::vector<std::complex<double>> w(half);
            for (std::size_t k = 0; k < half; ++k) {
                const double a = -2.0 * k_pi * static_cast<double>(k) / static_cast<double>(len);
                w[k]           = {std::cos(a), std::sin(a)};
            }
            for (std::size_t s = 0; s < n; s += len) {
                for (std::size_t k = 0; k < half; ++k) {
                    const std::complex<double> t = w[k] * x[s + k + half];
                    x[s + k + half]              = x[s + k] - t;
                    x[s + k] += t;
                }
            }
        }
        std::vector<double> mag(n / 2 + 1);
        for (std::size_t i = 0; i < mag.size(); ++i) {
            mag[i] = std::abs(x[i]) * 2.0 / static_cast<double>(n);
        }
        return mag;
    }

    /// Of a signal whose lines are on multiples of bin k: the largest line below 20 kHz of 48 kHz
    /// that is not one of them, against the largest that is, in dB.
    double largest_line(const std::vector<double>& y, long k) {
        const std::vector<double> mag   = magnitudes(y);
        const long                limit = static_cast<long>(20000.0 / 48000.0 * static_cast<double>(k_period));
        double                    top   = 0.0;
        double                    other = 0.0;
        for (long i = 1; i <= limit; ++i) {
            const double m = mag[static_cast<std::size_t>(i)];
            if (i % k == 0) {
                top = std::max(top, m);
            }
            else {
                other = std::max(other, m);
            }
        }
        return db(other / top);
    }

    /// A period of a saw of k cycles in `k_period` frames at the base rate, after 64 frames.
    template <typename S>
    std::vector<double> saw_period(long k) {
        const catenae::oscillator<S, 1> osc(
            design<S>{oscillator_shape::saw, static_cast<double>(k) / static_cast<double>(k_period)});
        const std::vector<S> out = run(osc, k_period + 64, {4096});
        return std::vector<double>(out.begin() + 64, out.end());
    }

    /// A period of the same saw at twice the rate through a decimator by 2, one channel of two,
    /// after 16,384 output frames.
    template <typename S, typename Decimator>
    std::vector<double> twice_period(long k) {
        const auto path = catenae::emit{catenae::oscillator<S, 2>(design<S>{
                              oscillator_shape::saw, static_cast<double>(k) / static_cast<double>(2 * k_period)})}
                          | Decimator{};
        auto                      memory = std::make_unique<catenae::memory_of<decltype(path)>>();
        std::array<S, 2 * 64 * 2> in{};
        std::array<S, 64 * 2>     out{};
        std::vector<double>       kept;
        kept.reserve(k_period);
        path.reset(memory->state);
        for (std::size_t done = 0; done < 16384 + k_period; done += 64) {
            const std::size_t made = path.process(*memory, in, out);
            EXPECT_EQ(made, 64u);
            if (done >= 16384) {
                for (std::size_t n = 0; n < 2 * made; n += 2) {
                    kept.push_back(static_cast<double>(out[n]));
                }
            }
        }
        return kept;
    }


    // A saw's harmonic m at m f is the ideal saw's, 2 / (pi m), times sinc^2(m f): the kernel's
    // droop, read at every harmonic below 20 kHz of a saw at 440.2 Hz of 48 kHz.
    // @relation(CAT-OSCILLATOR-013, scope=function)
    TYPED_TEST(oscillator_limits, AHarmonicDroopsBySincSquared) {
        using sample                    = TypeParam;
        constexpr long            k     = 601;
        const std::vector<double> mag   = magnitudes(saw_period<sample>(k));
        double                    worst = 0.0;
        for (long m = 1; m * k <= 27306; ++m) {
            const double f       = static_cast<double>(m * k) / static_cast<double>(k_period);
            const double sinc    = std::sin(k_pi * f) / (k_pi * f);
            const double ideal   = 2.0 / (k_pi * static_cast<double>(m));
            const double got     = mag[static_cast<std::size_t>(m * k)] / ideal;
            const double formula = sinc * sinc;
            worst                = std::max(worst, std::fabs(db(got) - db(formula)));
        }
        EXPECT_LT(worst, 0.001) << "dB from the formula, at the worst harmonic";
        // The requirement's figures, to their last digit: the droop's error, the harmonics nearest
        // 5, 10, 16 and 20 kHz, and the formula at those frequencies.
        if (sizeof(sample) == sizeof(float)) {
            EXPECT_NEAR(worst, 4.2e-9, 0.05e-9);
        }
        else {
            EXPECT_NEAR(worst, 1.3e-11, 0.05e-11);
        }
        constexpr std::array<long, 4>   nearest  = {11, 22, 36, 45};
        constexpr std::array<double, 4> harmonic = {-0.29, -1.18, -3.23, -5.17};
        constexpr std::array<double, 4> hz       = {5000.0, 10000.0, 16000.0, 20000.0};
        constexpr std::array<double, 4> formula  = {-0.31, -1.26, -3.30, -5.28};
        for (std::size_t i = 0; i < nearest.size(); ++i) {
            const double ideal = 2.0 / (k_pi * static_cast<double>(nearest[i]));
            EXPECT_NEAR(db(mag[static_cast<std::size_t>(nearest[i] * k)] / ideal), harmonic[i], 0.005) << nearest[i];
            const double at = hz[i] / 48000.0;
            EXPECT_NEAR(db(std::pow(std::sin(k_pi * at) / (k_pi * at), 2.0)), formula[i], 0.005) << at;
        }
        std::printf("[ measure ] %s: a saw's harmonics below 20 kHz, the droop within %.2e dB of sinc^2 at worst; "
                    "the harmonics nearest 5, 10, 16 and 20 kHz",
                    name_of<sample>(), worst);
        for (const long m : {11L, 22L, 36L, 45L}) {
            const double ideal = 2.0 / (k_pi * static_cast<double>(m));
            std::printf(" %.2f", db(mag[static_cast<std::size_t>(m * k)] / ideal));
        }
        std::printf(" dB\n");
    }


    // The lines a saw leaves at the base rate, at the five tones.
    // @relation(CAT-OSCILLATOR-014, scope=function)
    TYPED_TEST(oscillator_limits, ASawsLinesAtTheBaseRate) {
        using sample                           = TypeParam;
        constexpr std::array<double, 5> limits = {-59.3, -47.4, -35.3, -29.2, -22.7};
        std::printf("[ measure ] %s: a saw's largest line, at 110.6, 440.2, 1760.0, 3520.8 and 7040.8 Hz:",
                    name_of<sample>());
        for (std::size_t i = 0; i < k_tones.size(); ++i) {
            const double got = largest_line(saw_period<sample>(k_tones[i]), k_tones[i]);
            EXPECT_NEAR(got, limits[i], 0.05) << k_tones[i];
            std::printf(" %.2f", got);
        }
        std::printf(" dB\n");
    }


    // The chain at twice the rate: its lines at the five tones and at 9516 Hz, where the rate of
    // 96 kHz folds a harmonic under 20 kHz, through each decimator.
    // @relation(CAT-OSCILLATOR-016, scope=function)
    TYPED_TEST(oscillator_limits, TheChainAtTwiceTheRateHasFewerLines) {
        using sample                                = TypeParam;
        using fir                                   = catenae::down2<sample, 2>;
        using iir                                   = catenae::iir_down2<sample, 2>;
        constexpr std::array<long, 6>   bins        = {151, 601, 2403, 4807, 9613, 12993};
        constexpr std::array<double, 6> through_fir = {-81.5, -69.5, -58.8, -52.7, -46.6, -42.5};
        constexpr std::array<double, 6> through_iir = {-81.3, -69.4, -58.8, -52.7, -46.6, -42.4};
        std::printf("[ measure ] %s: a saw at twice the rate, its largest line at 110.6, 440.2, 1760.0, 3520.8, "
                    "7040.8 and 9516.1 Hz\n",
                    name_of<sample>());
        std::printf("[ measure ]   into down2:    ");
        for (std::size_t i = 0; i < bins.size(); ++i) {
            const double got = largest_line(twice_period<sample, fir>(bins[i]), bins[i]);
            EXPECT_NEAR(got, through_fir[i], 0.05) << bins[i];
            std::printf(" %.2f", got);
        }
        std::printf(" dB\n[ measure ]   into iir_down2:");
        for (std::size_t i = 0; i < bins.size(); ++i) {
            const double got = largest_line(twice_period<sample, iir>(bins[i]), bins[i]);
            EXPECT_NEAR(got, through_iir[i], 0.05) << bins[i];
            std::printf(" %.2f", got);
        }
        std::printf(" dB\n");
    }

#endif // !CATENAE_TEST_EMULATED


    /// The largest magnitude the chain at twice the rate writes after 1,024 output frames, 4,096
    /// in all, a saw or a pulse or a triangle of unit amplitude.
    template <typename S, typename Decimator>
    double chain_largest(const design<S>& d) {
        const auto                path   = catenae::emit{catenae::oscillator<S, 2>(d)} | Decimator{};
        auto                      memory = std::make_unique<catenae::memory_of<decltype(path)>>();
        std::array<S, 2 * 64 * 2> in{};
        std::array<S, 64 * 2>     out{};
        double                    largest = 0.0;
        path.reset(memory->state);
        for (std::size_t done = 0; done < 4096; done += 64) {
            const std::size_t made = path.process(*memory, in, out);
            if (done >= 1024) {
                for (std::size_t n = 0; n < 2 * made; ++n) {
                    largest = std::max(largest, std::fabs(static_cast<double>(out[n])));
                }
            }
        }
        return largest;
    }


    // The chain at twice the rate rings past the amplitude at an edge, as a low-pass does: its
    // largest sample, designs from 20 Hz to 20 kHz of 48 kHz.
    // @relation(CAT-OSCILLATOR-016, scope=function)
    TYPED_TEST(oscillator_limits, TheChainAtTwiceTheRateRingsWithinItsLimit) {
        using sample = TypeParam;
        using fir    = catenae::down2<sample, 2>;
        using iir    = catenae::iir_down2<sample, 2>;
#if defined(CATENAE_TEST_EMULATED)
        constexpr int designs = 8;
#else
        constexpr int designs = 250;
#endif
        struct row {
            const char*      what;
            oscillator_shape shape;
            double           low, high; // the width's range
            double           fir_limit, iir_limit;
        };
        const row rows[] = {{"saw", oscillator_shape::saw, 0.5, 0.5, 1.13, 1.36},
                            {"pulse, width 0.5", oscillator_shape::pulse, 0.5, 0.5, 1.35, 1.79},
                            {"pulse, width 0.05 to 0.95", oscillator_shape::pulse, 0.05, 0.95, 1.35, 1.79},
                            {"triangle", oscillator_shape::triangle, 0.5, 0.5, 1.0, 1.0}};
        uniform   u{0x9E3779B9u};
        for (const row& r : rows) {
            double most_fir = 0.0;
            double most_iir = 0.0;
            for (int i = 0; i < designs; ++i) {
                const double   hz = 20.0 * std::pow(1000.0, u());
                design<sample> d{r.shape, hz / 96000.0, sample(1), 0.0, r.low + (r.high - r.low) * u()};
                most_fir = std::max(most_fir, chain_largest<sample, fir>(d));
                most_iir = std::max(most_iir, chain_largest<sample, iir>(d));
            }
            EXPECT_LE(most_fir, r.fir_limit) << r.what;
            EXPECT_LE(most_iir, r.iir_limit) << r.what;
#if !defined(CATENAE_TEST_EMULATED)
            if (r.shape == oscillator_shape::saw) {
                EXPECT_NEAR(most_fir, 1.13, 0.005) << "the requirement's figure for a saw through down2, reached";
            }
#endif
            std::printf("[ measure ] %s: the chain at twice the rate, %d designs, a %s: largest %.4f into down2, "
                        "%.4f into iir_down2\n",
                        name_of<sample>(), designs, r.what, most_fir, most_iir);
        }
    }


    // What an image links is the link's to show: on the Cortex-M legs where double is software,
    // link_gate.OscillatorImageHasNoSoftwareDouble holds a float voice of constant designs to
    // holding none, and link_gate.AnOscillatorRetunedAtRunTimeLinksSoftwareDouble shows that a
    // design made at run time links it (bench/CMakeLists.txt). Here, the two ways: a constant
    // design is realised in a constant expression, every control included, and one made at run
    // time is the same oscillator.
    // @relation(CAT-OSCILLATOR-017, scope=function)
    TYPED_TEST(oscillator_limits, AConstantDesignIsRealisedAtCompileTime) {
        using sample        = TypeParam;
        using voice_t       = catenae::oscillator<sample, 2, oscillator_control::frequency | oscillator_control::sync>;
        constexpr auto    d = design<sample>{}.with_frequency(440.0 / 48000.0).with_amplitude(sample(0.5));
        constexpr voice_t constant(d);
        constexpr catenae::phasor<sample, catenae::phasor_control::frequency> source(110.0 / 48000.0);
        static_assert(constant.increment() > 0 && source.increment() > 0, "realised at compile time");
        static_assert(constant.design().amplitude > sample(0.49), "and read back in one");
        volatile double     at_run_time = 440.0 / 48000.0;
        const voice_t       made(design<sample>{}.with_frequency(at_run_time).with_amplitude(sample(0.5)));
        std::vector<sample> frequency(256, sample(0.02));
        std::vector<sample> sync(256, sample(0));
        EXPECT_EQ(made.increment(), constant.increment());
        EXPECT_EQ(run(made, 256, {64}, frequency.data(), sync.data()),
                  run(constant, 256, {64}, frequency.data(), sync.data()));
    }


    /// A synced sine's two samples about a restart, before the clamp, by the kernel's two
    /// expressions in long double: the step and the turn of the slope at the restart's fraction.
    struct restart_pair {
        long double now;
        long double next;
    };

    template <typename S>
    restart_pair synced_sine(long double amplitude, std::uint32_t u1, std::int32_t inc, std::uint32_t start,
                             std::int32_t source_before, std::int32_t source_now) {
        const auto          sp     = oscillator_test::split<S>(source_before, source_now, inc);
        const long double   d      = static_cast<long double>(sp.d);
        const std::uint32_t before = u1 + static_cast<std::uint32_t>(inc - sp.after);
        const auto          angle  = [](std::uint32_t w) {
            return oscillator_test::k_two_pi * static_cast<long double>(w) / oscillator_test::k_cycle;
        };
        const long double h    = amplitude * (std::sin(angle(start)) - std::sin(angle(before)));
        const long double turn = oscillator_test::k_two_pi * amplitude
                                 * (std::cos(angle(start)) - std::cos(angle(before))) * static_cast<long double>(inc)
                                 / oscillator_test::k_cycle;
        const long double rest = 1.0L - d;
        return {amplitude * std::sin(angle(u1)) + h * d * d / 2.0L + turn * d * d * d / 6.0L,
                amplitude * std::sin(angle(start + static_cast<std::uint32_t>(sp.after))) - h * rest * rest / 2.0L
                    + turn * rest * rest * rest / 6.0L};
    }

    /// The synced sine's samples 1 and 2 where its sync source rises through 0 between frames 0
    /// and 1, `dm` of the way from the later, with the phase at frame 1 `u1`.
    template <typename S>
    std::array<S, 3> synced_run(const catenae::oscillator<S, 1, oscillator_control::sync>& g, std::uint32_t u1,
                                double dm) {
        typename catenae::oscillator<S, 1, oscillator_control::sync>::state st{};
        g.reset(st);
        st.phase = u1 - static_cast<std::uint32_t>(g.increment());
        std::array<S, 3>       out{};
        const std::array<S, 3> sync{static_cast<S>(-(1.0 - dm) * 0.5), static_cast<S>(dm * 0.5), S(0.75)};
        g.generate(st, catenae::span<S>(out), catenae::span<const S>(sync));
        return out;
    }


    struct restart_measure {
        double excess; ///< the kernel's largest sample less 1
        double stage;  ///< the stage's sample against the clamp of the kernel's, at worst
    };

    /// A synced sine restarted from each of `grid` phases at each of `places` fractions of a
    /// frame: what its kernel reaches, and how far the stage's samples are from its clamp.
    template <typename S>
    restart_measure restarts_over(const catenae::oscillator<S, 1, oscillator_control::sync>& g, int grid, int places) {
        const auto      step  = static_cast<std::uint32_t>(4294967296.0 / grid);
        const auto      start = static_cast<std::uint32_t>(g.design().phase * 4294967296.0);
        const auto      held  = [](long double v) { return static_cast<double>(std::max(-1.0L, std::min(1.0L, v))); };
        restart_measure m{0.0, 0.0};
        for (int j = 0; j < grid; ++j) {
            for (int k = 0; k < places; ++k) {
                const double        dm  = static_cast<double>(k) / places;
                const std::uint32_t u1  = static_cast<std::uint32_t>(j) * step + 0x01234567u;
                const auto          out = synced_run(g, u1, dm);
                const restart_pair  ref =
                    synced_sine<S>(1.0L, u1, g.increment(), start,
                                   catenae::detail::oscillator_phase(static_cast<S>(-(1.0 - dm) * 0.5)),
                                   catenae::detail::oscillator_phase(static_cast<S>(dm * 0.5)));
                m.excess =
                    std::max(m.excess, static_cast<double>(std::max(std::fabs(ref.now), std::fabs(ref.next))) - 1.0);
                m.stage = std::max(m.stage, std::fabs(static_cast<double>(out[1]) - held(ref.now)));
                m.stage = std::max(m.stage, std::fabs(static_cast<double>(out[2]) - held(ref.next)));
                EXPECT_LE(std::fabs(static_cast<double>(out[1])), 1.0);
                EXPECT_LE(std::fabs(static_cast<double>(out[2])), 1.0);
            }
        }
        return m;
    }


    // A synced sine's restart turns its slope, and the kernel's sixth of the turn can take a
    // sample past the amplitude: by at most sqrt(1 + (pi c)^2 / 9) - 1 of it, every frequency
    // within c of Nyquist, which the clamp holds; a design of phase 0 passes nothing within half
    // of Nyquist. The stage's samples are the clamp of the kernel's, over a grid of restarts.
    // @relation(CAT-OSCILLATOR-015, scope=function)
    TYPED_TEST(oscillator_limits, ASyncedSinesRestartIsWithinItsClosedForm) {
        using sample = TypeParam;
        using synced = catenae::oscillator<sample, 1, oscillator_control::sync>;
#if defined(CATENAE_TEST_EMULATED)
        constexpr int grid = 16;
#else
        constexpr int grid = 96;
#endif
        double stage = 0.0; // the stage's sample against the clamp of the kernel's
        std::printf("[ measure ] %s: a synced sine, the largest sample before the clamp less 1, every frequency within",
                    name_of<sample>());
        for (const auto& quoted :
             {std::array<double, 2>{0.125, 0.0085}, {0.25, 0.0337}, {0.5, 0.1288}, {1.0, 0.4480}}) {
            const double c      = quoted[0];
            const double w      = k_pi * c;
            const double closed = std::sqrt(1.0 + w * w / 9.0) - 1.0;
            EXPECT_NEAR(closed, quoted[1], 0.00005) << "the requirement's figure, " << c;
            double any  = 0.0;
            double zero = 0.0;
            for (int direction = 0; direction < 2; ++direction) {
                const double f = (direction == 0 ? 1.0 : -1.0) * (0.5 * c - 1.0 / 4294967296.0);
                for (int i = 0; i < grid; ++i) {
                    const synced g(design<sample>{oscillator_shape::sine, f, sample(1), static_cast<double>(i) / grid});
                    const restart_measure m = restarts_over(g, grid, i == 0 ? 32 : 8);
                    any                     = std::max(any, m.excess);
                    if (i == 0) {
                        zero = std::max(zero, m.excess);
                    }
                    stage = std::max(stage, m.stage);
                }
            }
            // The restart that reaches it: on a sample, from x past a peak to x short of it, tan x = w / 3.
            const double       x  = std::atan(w / 3.0);
            const auto         xw = static_cast<std::uint32_t>(x / (2.0 * k_pi) * 4294967296.0);
            const synced       g(design<sample>{oscillator_shape::sine, 0.5 * c - 1.0 / 4294967296.0, sample(1),
                                                static_cast<double>(0x40000000u - xw) / 4294967296.0});
            const auto         inc     = static_cast<std::uint32_t>(g.increment());
            const auto         out     = synced_run(g, 0x40000000u + xw - inc, 0.0);
            const restart_pair at      = synced_sine<sample>(1.0L, 0x40000000u + xw - inc, g.increment(),
                                                             static_cast<std::uint32_t>(g.design().phase * 4294967296.0),
                                                             catenae::detail::oscillator_phase(sample(-0.5)),
                                                             catenae::detail::oscillator_phase(sample(0)));
            const double       reached = static_cast<double>(at.next) - 1.0;
            EXPECT_EQ(out[2], sample(1)) << "held at the amplitude, " << c;
            EXPECT_LE(any, closed + 1e-9) << c;
            EXPECT_GT(reached, 0.999 * closed) << c;
            EXPECT_LE(reached, closed + 1e-9) << c;
            if (c <= 0.5) {
                EXPECT_LE(zero, 1e-12) << "a design of phase 0 within half of Nyquist, " << c;
            }
#if !defined(CATENAE_TEST_EMULATED)
            else {
                EXPECT_NEAR(zero, 0.2928, 0.00005) << "the requirement's figure for a design of phase 0 at Nyquist";
            }
#endif
            std::printf(" %.3g of Nyquist %.4f, the grid %.4f, phase 0 %.4f (closed form %.4f);", c, reached, any, zero,
                        closed);
        }
        std::printf("\n");
        EXPECT_LT(stage, rounding<sample>) << "the stage's samples are the clamp of the kernel's";
        std::printf("[ measure ] %s: a synced sine's samples against the clamp of the kernel's, %.3e at worst\n",
                    name_of<sample>(), stage);
    }


    // A synced oscillator whose sync source is a phasor of its frequency follows the free
    // oscillator of its design: the phasor's word read back finds the restart's fraction to a
    // word in double and to 256 words in float, so a sample moves by at most that fraction of a
    // frame times the step. Under one frequency control the two stay together for ever.
    // @relation(CAT-OSCILLATOR-018, scope=function)
    TYPED_TEST(oscillator_limits, ASyncedOscillatorFollowsAPhasorOfItsFrequency) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        constexpr std::size_t frames = 4096;
#else
        constexpr std::size_t frames = 100000;
#endif
        constexpr double words = sizeof(sample) == sizeof(float) ? 256.0 : 1.0;
        double           worst = 0.0; // the largest difference times the smallest increment, over the step's words
        for (const oscillator_shape shape :
             {oscillator_shape::saw, oscillator_shape::pulse, oscillator_shape::triangle, oscillator_shape::sine}) {
            for (const double f : {0.0004, 0.00917, 0.0731, -0.0517, 0.31}) {
                const design<sample> d{shape, f, sample(1), 0.0, 0.37};
                const auto           source = run(catenae::phasor<sample>(f), frames, {64});
                const auto           free   = run(catenae::oscillator<sample, 1>(d), frames, {64});
                const auto           synced =
                    run(catenae::oscillator<sample, 1, oscillator_control::sync>(d), frames, {64}, source.data());
                const double inc = std::fabs(static_cast<double>(catenae::oscillator<sample, 1>(d).increment()));
                for (std::size_t n = 0; n < frames; ++n) {
                    const double diff = std::fabs(static_cast<double>(synced[n]) - static_cast<double>(free[n]));
                    ASSERT_LE(diff, 2.0 * (words + 1.0) / inc + rounding<sample>) << n << " at " << f;
                    worst = std::max(worst, (diff - rounding<sample>)*inc / (2.0 * words));
                }
            }
        }
        // Under one frequency control, a phasor and an oscillator make the same increments.
        std::vector<sample> control(frames);
        for (std::size_t i = 0; i < frames; ++i) {
            control[i] = static_cast<sample>(0.03 + 0.025 * std::sin(0.0013 * static_cast<double>(i)));
        }
        const design<sample> d{oscillator_shape::saw, 0.03, sample(1)};
        const auto           source =
            run(catenae::phasor<sample, catenae::phasor_control::frequency>(0.03), frames, {64}, control.data());
        const auto free =
            run(catenae::oscillator<sample, 1, oscillator_control::frequency>(d), frames, {64}, control.data());
        const auto synced =
            run(catenae::oscillator<sample, 1, oscillator_control::frequency | oscillator_control::sync>(d), frames,
                {64}, control.data(), source.data());
        const double smallest = 0.005 * 2147483648.0;
        for (std::size_t n = 0; n < frames; ++n) {
            ASSERT_LE(std::fabs(static_cast<double>(synced[n]) - static_cast<double>(free[n])),
                      2.0 * (words + 1.0) / smallest + rounding<sample>)
                << n;
        }
        std::printf("[ measure ] %s: a synced oscillator following a phasor, its largest difference %.3f of the "
                    "step's share of %g words\n",
                    name_of<sample>(), worst, words);
#if !defined(CATENAE_TEST_EMULATED)
        EXPECT_NEAR(worst, sizeof(sample) == sizeof(float) ? 0.982 : 1.155, 0.0005) << "the requirement's figure";
#endif
    }

} // namespace
