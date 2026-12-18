/// @file test_frequency_shifter.cpp
/// @brief `frequency_shifter` (include/catenae/frequency_shifter.h): one sideband over the band, the bypass,
/// the oscillator, the designer's refusals, the delay, the tail, float against double, and the two limits.
//
// Copyright 2026 Timothy Place
//
// MuTap's tests/test_frequency_shifter.cpp at c6ce7a7 (NOTICE.md), carried onto the stage: a unit cosine
// at f, shifted, settles for half a second (the slowest pole, 0.9975 in z^-2, decays by 1/e in about 800
// frames), then a Hann-windowed DFT over exactly one second, so that every whole hertz is a bin and the
// wanted line at f + shift, the image at f - shift and the input's own line leak nothing into each other.
// The analysis is in double on every target. MuTap's coefficients are Niemitalo's and these are the
// generator's, so its numbers are quoted beside the ones measured here, not pinned.

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/frequency_shifter.h"
#include "catenae_test/harness.h"

namespace {

    using catenae::frequency_shifter;
    using catenae::frequency_shifter_design;
    using catenae::frequency_shifter_spec;
    using catenae::status;
    using pair = catenae::hilbert_pair_design;

    constexpr double k_pi = 3.141592653589793238462643383279502884;

    /// A unit cosine at `hz` from frame 0, by a rotation in double, so no frame calls the maths library.
    template <typename S>
    std::vector<S> tone(double hz, double fs, std::size_t n) {
        std::vector<S>             x(n);
        const std::complex<double> step = std::polar(1.0, 2.0 * k_pi * hz / fs);
        std::complex<double>       z(1.0, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            x[i] = static_cast<S>(z.real());
            z *= step;
        }
        return x;
    }

    /// The Hann-windowed DFT of x at `hz` over [from, from + fs), its phase referred to frame 0.
    template <typename S>
    std::complex<double> dft_at(const std::vector<S>& x, std::size_t from, double hz, double fs) {
        const auto                 n     = static_cast<std::size_t>(fs);
        const std::complex<double> step  = std::polar(1.0, -2.0 * k_pi * hz / fs);
        const std::complex<double> wstep = std::polar(1.0, 2.0 * k_pi / static_cast<double>(n));
        std::complex<double>       z     = std::polar(1.0, -2.0 * k_pi * hz * static_cast<double>(from) / fs);
        std::complex<double>       wz(1.0, 0.0);
        std::complex<double>       acc(0.0, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            const double w = 0.5 - 0.5 * wz.real();
            acc += w * static_cast<double>(x[from + i]) * z;
            z *= step;
            wz *= wstep;
        }
        return acc;
    }

    /// The shifter a spec asks for; the test fails where the designer refuses it.
    template <typename S, std::size_t Ch = 1>
    frequency_shifter<S, Ch> made(double fs, double shift) {
        const auto stage = frequency_shifter<S, Ch>::from_spec({static_cast<S>(fs), static_cast<S>(shift)});
        EXPECT_TRUE(stage.has_value()) << fs << " Hz, shift " << shift;
        return stage ? *stage : *frequency_shifter<S, Ch>::from_spec({static_cast<S>(fs), S(0)});
    }

    /// A shifter and its state from reset, run in calls of `split` frames.
    template <typename S, std::size_t Ch = 1>
    struct running {
        frequency_shifter<S, Ch>                 stage;
        typename frequency_shifter<S, Ch>::state st{};
        catenae::no_workspace                    ws{};

        explicit running(const frequency_shifter<S, Ch>& s)
        : stage(s) {
            stage.reset(st);
        }

        void run(const S* in, S* out, std::size_t frames, std::size_t split = 64) {
            for (std::size_t i = 0; i < frames; i += split) {
                const std::size_t k = std::min(split, frames - i);
                static_cast<void>(stage.run(st, ws, catenae::span<const S>(in + i * Ch, k * Ch),
                                            catenae::span<S>(out + i * Ch, k * Ch)));
            }
        }
    };

    /// x shifted, mono, in calls of `split` frames.
    template <typename S>
    std::vector<S> shifted(const std::vector<S>& x, double fs, double shift, std::size_t split = 64) {
        running<S>     r(made<S>(fs, shift));
        std::vector<S> y(x.size());
        r.run(x.data(), y.data(), x.size(), split);
        return y;
    }


    /// x shifted as `shifted` shifts it, its frames from `from` on alone kept: a measurement past its
    /// settling holds no more than it reads, as two seconds in double need on the M55, whose heap is 2 MB.
    template <typename S>
    std::vector<S> shifted_from(const std::vector<S>& x, double fs, double shift, std::size_t from) {
        running<S>        r(made<S>(fs, shift));
        std::array<S, 64> discard{};
        for (std::size_t i = 0; i < from; i += discard.size()) {
            r.run(x.data() + i, discard.data(), std::min(discard.size(), from - i));
        }
        std::vector<S> y(x.size() - from);
        r.run(x.data() + from, y.data(), y.size());
        return y;
    }

    /// Uniform noise in [-1, 1), MuTap's 64-bit LCG: the same stream on every target.
    class lcg_noise {
      public:
        explicit lcg_noise(std::uint64_t seed)
        : m_state(seed) {}

        double next() {
            m_state = m_state * 6364136223846793005ULL + 1442695040888963407ULL;
            return static_cast<double>(m_state >> 11) * 0x1.0p-52 - 1.0;
        }

      private:
        std::uint64_t m_state;
    };

    template <typename S>
    std::vector<S> noise(std::size_t n, std::uint64_t seed) {
        std::vector<S> x(n);
        lcg_noise      gen(seed);
        for (S& v : x) {
            v = static_cast<S>(gen.next());
        }
        return x;
    }

    /// The image's rejection at f, in dB, from the pair's response with its coefficients as S rounds them:
    /// G(f) = (A0(-z^2) + j z^-1 A1(-z^2)) / 2 and the ratio |G(f)| / |G(-f)|.
    template <typename S>
    double response_rejection_db(double f) {
        const auto g = [](double fr) {
            const std::complex<double> zi = std::polar(1.0, -2.0 * k_pi * fr);
            const std::complex<double> w  = -zi * zi;
            std::complex<double>       a0(1.0, 0.0);
            std::complex<double>       a1(1.0, 0.0);
            for (std::size_t i = 0; i < 4; ++i) {
                const auto c0 = static_cast<double>(static_cast<S>(pair::coefficients[2 * i]));
                const auto c1 = static_cast<double>(static_cast<S>(pair::coefficients[2 * i + 1]));
                a0 *= (c0 + w) / (1.0 + c0 * w);
                a1 *= (c1 + w) / (1.0 + c1 * w);
            }
            return 0.5 * (a0 + std::complex<double>(0.0, 1.0) * zi * a1);
        };
        return 20.0 * std::log10(std::abs(g(f)) / std::abs(g(-f)));
    }

    template <typename S>
    class frequency_shifter_formats : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(frequency_shifter_formats,
                     formats, ); // the empty name generator: Clang asks for the third argument

    // A tone at f comes out at f + shift at its own level, its image at f - shift and its own line far
    // below. The rejection is the pair's at f and does not depend on the shift. Measured here (dB), and
    // MuTap's beside it, which differs by its coefficients alone:
    //
    //   f (Hz)          30      100      300     1000     4000
    //   48 kHz       44.26    55.62    44.80    49.01    44.34     MuTap 44.25 55.67 44.80 49.00 44.34
    //   16 kHz       62.32    44.80    45.72    53.98    > 100     MuTap 62.20 44.80 45.72 53.99
    //
    // Each is at least the band's 44.24 dB; the gain is within 0.0002 dB.
    // @relation(CAT-FREQUENCY-SHIFTER-001, scope=function)
    TYPED_TEST(frequency_shifter_formats, ATonesImageIsFarBelowItAcrossTheBand) {
        const double points[][2] = {{48000.0, 30.0},   {48000.0, 100.0}, {48000.0, 300.0}, {48000.0, 1000.0},
                                    {48000.0, 4000.0}, {16000.0, 30.0},  {16000.0, 100.0}, {16000.0, 300.0},
                                    {16000.0, 1000.0}, {16000.0, 4000.0}};
        for (const auto& p : points) {
            const double fs     = p[0];
            const double f      = p[1];
            const auto   settle = static_cast<std::size_t>(fs / 2.0);
            const auto   x      = tone<TypeParam>(f, fs, settle + static_cast<std::size_t>(fs));
            for (const double s : {2.0, 5.0, -5.0}) {
                const auto   y       = shifted(x, fs, s);
                const double want    = std::abs(dft_at(y, settle, f + s, fs));
                const double image   = std::abs(dft_at(y, settle, f - s, fs));
                const double carrier = std::abs(dft_at(y, settle, f, fs));
                const double gain_db = 20.0 * std::log10(want / (fs / 4.0)); // a unit cosine under Hann: N / 4
                const double rej_db  = 20.0 * std::log10(want / image);
                const double car_db  = 20.0 * std::log10(want / carrier);
                std::printf("[ shifter ] fs %5.0f f %5.0f shift %+2.0f: gain %+.5f dB, image %.2f dB, input %.2f dB"
                            " below\n",
                            fs, f, s, gain_db, rej_db, car_db);
                EXPECT_LT(std::fabs(gain_db), 0.0002) << fs << " " << f << " " << s;
                EXPECT_GT(rej_db, 44.24) << fs << " " << f << " " << s;
                EXPECT_GT(car_db, 110.0) << fs << " " << f << " " << s;
            }
        }
    }

    // The band's floor, from the pair's response at 4,001 frequencies from its edge to a quarter of the
    // rate, the coefficients as the format rounds them, and its mirror above: at least 44.24 dB, the least
    // at the edges (44.2464 in float, 44.2468 in double). The closed form's attenuation is 44.2544.
    // @relation(CAT-FREQUENCY-SHIFTER-001, CAT-IIR-TABLES-004, scope=function)
    TYPED_TEST(frequency_shifter_formats, TheBandHoldsItsFloorEverywhere) {
        double least = 1e9;
        for (int k = 0; k <= 4000; ++k) {
            const double f = pair::band_edge * std::pow(0.25 / pair::band_edge, static_cast<double>(k) / 4000.0);
            least = std::min({least, response_rejection_db<TypeParam>(f), response_rejection_db<TypeParam>(0.5 - f)});
        }
        std::printf("[ shifter ] the band's least rejection: %.4f dB\n", least);
        EXPECT_GT(least, 44.24);
        EXPECT_LT(least, 44.25);
        EXPECT_NEAR(pair::stopband_db, 44.2544, 1e-4);
    }

    // A shift of 0 copies the input, bit for bit, out of place and in place, from reset and after running
    // shifted; the paths run beneath it, so their joints are those of a shifter that never stopped.
    // @relation(CAT-FREQUENCY-SHIFTER-002, scope=function)
    TYPED_TEST(frequency_shifter_formats, AShiftOfZeroCopiesItsInput) {
        using sample = TypeParam;
        const auto x = noise<sample>(48000, 7);
        EXPECT_EQ(shifted(x, 48000.0, 0.0), x);
        EXPECT_EQ(made<sample>(48000.0, 0.0).latency().nominal, 0.0f);

        running<sample>     live(made<sample>(48000.0, 5.0));
        running<sample>     through(made<sample>(48000.0, 5.0));
        std::vector<sample> z = x;
        std::vector<sample> w(x.size());
        live.run(z.data(), z.data(), 24000);
        through.run(x.data(), w.data(), 24000);
        live.stage.set_design(made<sample>(48000.0, 0.0).design());
        live.run(z.data() + 24000, z.data() + 24000, 24000);
        through.run(x.data() + 24000, w.data() + 24000, 24000);
        for (std::size_t i = 24000; i < x.size(); ++i) {
            ASSERT_EQ(z[i], x[i]) << "frame " << i;
        }
        EXPECT_EQ(live.st.joints, through.st.joints);
        EXPECT_EQ(live.st.quadrature, through.st.quadrature);
    }

    // The oscillator: a design set between calls takes its step from the next frame and keeps the phase,
    // and its Newton step falls every 64 frames counted from reset, so any split gives the same bits; every
    // channel is shifted alike.
    // @relation(CAT-FREQUENCY-SHIFTER-003, scope=function)
    TYPED_TEST(frequency_shifter_formats, TheOscillatorKeepsItsPhaseAndItsClock) {
        using sample = TypeParam;
        const auto x = noise<sample>(9600, 3);
        const auto a = shifted(x, 48000.0, 5.0, 64);
        for (const std::size_t split : {std::size_t{1}, std::size_t{7}, std::size_t{100}, std::size_t{9600}}) {
            EXPECT_EQ(shifted(x, 48000.0, 5.0, split), a) << "calls of " << split;
        }
        EXPECT_TRUE(catenae_test::reset_ignores_storage(made<sample, 2>(48000.0, 5.0)));
        EXPECT_TRUE(catenae_test::counts_are_exact(made<sample, 2>(48000.0, 5.0)));
        EXPECT_TRUE(catenae_test::arrival_numbers_hold(made<sample, 2>(48000.0, 5.0), true));
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(made<sample, 2>(48000.0, -3.0)));

        // A change of shift: the phase is the state's, which set_design() leaves alone.
        running<sample>     changed(made<sample>(48000.0, 5.0));
        std::vector<sample> y(x.size());
        changed.run(x.data(), y.data(), 4800);
        running<sample> fresh(made<sample>(48000.0, -3.0));
        fresh.st = changed.st;
        changed.stage.set_design(made<sample>(48000.0, -3.0).design());
        std::vector<sample> u(x.size());
        changed.run(x.data() + 4800, y.data() + 4800, 4800);
        fresh.run(x.data() + 4800, u.data() + 4800, 4800);
        EXPECT_TRUE(std::equal(y.begin() + 4800, y.end(), u.begin() + 4800));

        // Two channels of one input are one channel's output twice.
        std::vector<sample> two(2 * x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            two[2 * i]     = x[i];
            two[2 * i + 1] = x[i];
        }
        running<sample, 2>  stereo(made<sample, 2>(48000.0, 5.0));
        std::vector<sample> out(two.size());
        stereo.run(two.data(), out.data(), x.size());
        for (std::size_t i = 0; i < x.size(); ++i) {
            ASSERT_EQ(out[2 * i], a[i]) << i;
            ASSERT_EQ(out[2 * i + 1], a[i]) << i;
        }
    }

#if !defined(CATENAE_TEST_EMULATED) // 28.8 million frames: the hosts alone, a skip failing a bare-metal image

    // The float oscillator holds its level for ten minutes: a 1 kHz tone shifted 5 Hz at 48 kHz, its RMS in
    // the last second against the second second. MuTap measured a drift of -5.548e-09 dB. On the hosts
    // alone: 28.8 million frames.
    // @relation(CAT-FREQUENCY-SHIFTER-003, scope=function)
    TEST(frequency_shifter, TheFloatOscillatorHoldsItsLevelForTenMinutes) {
        const double       fs    = 48000.0;
        const auto         cycle = tone<float>(1000.0, fs, 48);
        std::vector<float> x(64 * 48);
        for (std::size_t i = 0; i < x.size(); ++i) {
            x[i] = cycle[i % 48];
        }
        running<float>     r(made<float>(fs, 5.0));
        std::vector<float> y(x.size());
        const auto         second = static_cast<std::size_t>(fs);
        const std::size_t  total  = 600 * second;
        double             first  = 0.0;
        double             last   = 0.0;
        for (std::size_t t = 0; t < total; t += x.size()) {
            r.run(x.data(), y.data(), x.size());
            for (std::size_t i = 0; i < y.size(); ++i) {
                const std::size_t k = t + i;
                const auto        v = static_cast<double>(y[i]);
                if (k >= second && k < 2 * second) {
                    first += v * v;
                }
                else if (k >= total - second) {
                    last += v * v;
                }
            }
        }
        const double a     = std::sqrt(first / static_cast<double>(second));
        const double b     = std::sqrt(last / static_cast<double>(second));
        const double drift = 20.0 * std::log10(b / a);
        std::printf("[ shifter ] RMS in second 2 %.9f, in second 600 %.9f: a drift of %.3e dB\n", a, b, drift);
        EXPECT_LT(std::fabs(drift), 1e-5);
        EXPECT_NEAR(b, std::sqrt(0.5), 1e-5);
    }

#endif

    // The designer refuses a rate that is not finite or not above 0 as an invalid argument, and a shift that
    // is not finite or is half the rate or more in magnitude as out of range, each in S.
    // @relation(CAT-FREQUENCY-SHIFTER-004, scope=function)
    TYPED_TEST(frequency_shifter_formats, TheDesignerRefusesWhatItCannotMake) {
        using sample     = TypeParam;
        using design     = frequency_shifter_design<sample>;
        const sample inf = std::numeric_limits<sample>::infinity();
        const sample nan = std::numeric_limits<sample>::quiet_NaN();
        const auto   why = [](sample rate, sample shift) {
            const auto d = design::from_spec(frequency_shifter_spec<sample>{rate, shift});
            return d ? status{} : d.error();
        };
        EXPECT_EQ(why(sample(0), sample(5)), status::invalid_argument);
        EXPECT_EQ(why(sample(-48000), sample(5)), status::invalid_argument);
        EXPECT_EQ(why(nan, sample(5)), status::invalid_argument);
        EXPECT_EQ(why(inf, sample(5)), status::invalid_argument);
        EXPECT_EQ(why(sample(48000), nan), status::out_of_range);
        EXPECT_EQ(why(sample(48000), inf), status::out_of_range);
        EXPECT_EQ(why(sample(48000), sample(24000)), status::out_of_range);
        EXPECT_EQ(why(sample(48000), sample(-24000)), status::out_of_range);
        EXPECT_EQ(why(sample(16000), sample(8000)), status::out_of_range);
        EXPECT_EQ(why(sample(48000), sample(-5)), status{});
        EXPECT_EQ(why(sample(16000), sample(0)), status{});
        const auto d = design::from_spec(frequency_shifter_spec<sample>{}.with_shift_hz(sample(-2)));
        ASSERT_TRUE(d.has_value());
        EXPECT_EQ(d->spec().sample_rate, sample(48000));
        EXPECT_EQ(d->spec().shift_hz, sample(-2));
        EXPECT_FALSE(d->bypasses());
        EXPECT_FALSE((frequency_shifter<sample, 1>::from_spec({sample(48000), nan}).has_value()));
    }

    // The delay: latency() is the paths' mean group delay at a quarter of the rate and its largest stray over
    // the band, and the delay a tone's phase slope gives through the shifter is the mean of the two paths'
    // at f, the generator's formula (MuTap's table in brackets):
    //
    //   f (Hz)         100              200              300              1000
    //   48 kHz     2.5969 (2.5969)  1.3757 (1.3757)  0.9362 (0.9363)  0.2902 (0.2902)  ms
    //   16 kHz     2.8087 (2.8088)  1.4357 (1.4357)  0.9653 (0.9653)  0.2995 (0.2996)  ms
    // @relation(CAT-FREQUENCY-SHIFTER-005, CAT-IIR-TABLES-004, scope=function)
    TYPED_TEST(frequency_shifter_formats, ItsDelayIsThePathsMean) {
        using sample   = TypeParam;
        const auto lat = made<sample>(48000.0, 5.0).latency();
        EXPECT_EQ(lat.nominal, static_cast<float>(pair::group_delay_quarter));
        EXPECT_EQ(lat.deviation, static_cast<float>(pair::deviation));
        EXPECT_NEAR(lat.nominal, 1.8392, 1e-4);
        EXPECT_NEAR(lat.deviation, 424.09, 1e-2);
        EXPECT_FALSE((catenae::stage_traits<frequency_shifter<sample, 1>>::has_exact_latency));

        const double freqs[]   = {100.0, 200.0, 300.0, 1000.0};
        const double rows[][5] = {{48000.0, 2.5969, 1.3757, 0.9362, 0.2902}, {16000.0, 2.8087, 1.4357, 0.9653, 0.2995}};
        const double s         = 5.0;
        for (const auto& r : rows) {
            const double fs     = r[0];
            const auto   settle = static_cast<std::size_t>(fs / 2.0);
            const auto   n      = settle + static_cast<std::size_t>(fs);
            const auto   phase  = [&](double f) {
                const auto x = tone<sample>(f, fs, n);
                const auto y = shifted(x, fs, s);
                return std::arg(dft_at(y, settle, f + s, fs) / dft_at(x, settle, f, fs));
            };
            for (std::size_t k = 0; k < 4; ++k) {
                const double dphi = std::remainder(phase(freqs[k] + 1.0) - phase(freqs[k] - 1.0), 2.0 * k_pi);
                const double ms   = -dphi / (2.0 * k_pi * 2.0) * 1000.0;
                std::printf("[ shifter ] fs %5.0f: the delay at %4.0f Hz %.4f ms\n", fs, freqs[k], ms);
                EXPECT_NEAR(ms, r[k + 1], 0.01) << fs << " Hz, " << freqs[k] << " Hz";
            }
        }
    }

    // The tail: after a full-scale drive and tail_frames() zero frames, every joint and every output is within
    // the residue, exactly 0 where subnormals flush and else 350 smallest steps (measured 224 on a joint and
    // 233 on an output); after practical_tail_frames() what any drive leaves is 120 dB down.
    // @relation(CAT-FREQUENCY-SHIFTER-006, CAT-STAGE-019, scope=function)
    TYPED_TEST(frequency_shifter_formats, AfterItsTailItIsSilent) {
        using sample           = TypeParam;
        using stage            = frequency_shifter<sample, 2>;
        constexpr auto residue = static_cast<double>(stage::flush_residue());
        for (const std::uint64_t seed : {std::uint64_t{1}, std::uint64_t{2}}) {
            running<sample, 2>  r(made<sample, 2>(48000.0, 5.0));
            std::vector<sample> x = noise<sample>(2 * 4000, seed);
            for (sample& e : x) {
                e = e < sample(0) ? sample(-1) : sample(1);
            }
            std::vector<sample> y(x.size());
            r.run(x.data(), y.data(), 4000, 4000);
            std::vector<sample> zeros(2 * 4096, sample(0));
            std::vector<sample> out(zeros.size());
            std::size_t         left = stage::practical_tail_frames();
            double              most = 0.0;
            while (left > 0) {
                const std::size_t k = std::min<std::size_t>(left, 4096);
                r.run(zeros.data(), out.data(), k, k);
                left -= k;
            }
            for (std::size_t i = 0; i < 64; ++i) {
                r.run(zeros.data(), out.data(), 64, 64);
                for (std::size_t j = 0; j < 2 * 64; ++j) {
                    most = std::max(most, std::fabs(static_cast<double>(out[j])));
                }
            }
            EXPECT_LE(most, 1e-6) << "practical, seed " << seed;
            left = stage::tail_frames() - stage::practical_tail_frames() - 64 * 64;
            while (left > 0) {
                const std::size_t k = std::min<std::size_t>(left, 4096);
                r.run(zeros.data(), out.data(), k, k);
                left -= k;
            }
            for (const sample j : r.st.joints) {
                ASSERT_LE(std::fabs(static_cast<double>(j)), residue) << "seed " << seed;
            }
            for (const sample q : r.st.quadrature) {
                ASSERT_LE(std::fabs(static_cast<double>(q)), residue) << "seed " << seed;
            }
            r.run(zeros.data(), out.data(), 4096, 64);
            for (const sample v : out) {
                ASSERT_LE(std::fabs(static_cast<double>(v)), residue) << "seed " << seed;
            }
        }
    }

    // float tracks double over 10 s of full-band noise at 48 kHz through a change of shift, +5 to -3 Hz, at
    // 5 s. MuTap measured 4.402e-05 at most and -98.75 dB.
    // @relation(CAT-FREQUENCY-SHIFTER-007, scope=function)
    TEST(frequency_shifter, FloatTracksDouble) {
        constexpr std::size_t     n     = 480000;
        constexpr std::size_t     split = 64;
        lcg_noise                 gen(11);
        running<double>           d(made<double>(48000.0, 5.0));
        running<float>            f(made<float>(48000.0, 5.0));
        std::array<double, split> xd{};
        std::array<double, split> yd{};
        std::array<float, split>  xf{};
        std::array<float, split>  yf{};
        double                    most  = 0.0;
        double                    power = 0.0;
        double                    error = 0.0;
        for (std::size_t i = 0; i < n; i += split) {
            if (i == n / 2) {
                d.stage.set_design(made<double>(48000.0, -3.0).design());
                f.stage.set_design(made<float>(48000.0, -3.0).design());
            }
            for (std::size_t k = 0; k < split; ++k) {
                xd[k] = gen.next();
                xf[k] = static_cast<float>(xd[k]);
            }
            d.run(xd.data(), yd.data(), split, split);
            f.run(xf.data(), yf.data(), split, split);
            for (std::size_t k = 0; k < split; ++k) {
                const double e = static_cast<double>(yf[k]) - yd[k];
                most           = std::max(most, std::fabs(e));
                power += yd[k] * yd[k];
                error += e * e;
            }
        }
        const double db = 10.0 * std::log10(error / power);
        std::printf("[ shifter ] float - double over 10 s: at most %.3e, %.2f dB re the output\n", most, db);
        EXPECT_LT(most, 2e-4);
        EXPECT_LT(db, -90.0);
    }

    // Below the band's edge the pair leaves quadrature and the image returns: a tone at 10 Hz at 48 kHz,
    // shifted 5 Hz, has its image at 5 Hz only about 15 dB down, as the response says (15.27 dB).
    // @relation(CAT-FREQUENCY-SHIFTER-008, scope=function)
    TYPED_TEST(frequency_shifter_formats, BelowTheBandTheImageReturns) {
        using sample        = TypeParam;
        const double fs     = 48000.0;
        const auto   settle = static_cast<std::size_t>(fs);
        const auto   x      = tone<sample>(10.0, fs, settle + static_cast<std::size_t>(fs));
        const auto   y      = shifted_from(x, fs, 5.0, settle); // the second measured, from its frame 0
        const double rej    = 20.0 * std::log10(std::abs(dft_at(y, 0, 15.0, fs)) / std::abs(dft_at(y, 0, 5.0, fs)));
        std::printf("[ shifter ] 10 Hz at 48 kHz, shifted 5 Hz: the image %.2f dB down (the response's %.2f)\n", rej,
                    response_rejection_db<sample>(10.0 / fs));
        EXPECT_NEAR(rej, response_rejection_db<sample>(10.0 / fs), 0.5);
        EXPECT_LT(rej, 20.0);
    }

    // A switch to or from a shift of 0 steps: the bypass has no delay and no rotation, so the output leaves
    // the shifted, delayed tone for the input in one frame, and returns to it the same way. A 1 kHz tone at
    // 48 kHz moves by at most 0.131 between frames; across either switch it moves by more.
    // @relation(CAT-FREQUENCY-SHIFTER-009, scope=function)
    TYPED_TEST(frequency_shifter_formats, ASwitchToOrFromZeroSteps) {
        using sample          = TypeParam;
        const auto          x = tone<sample>(1000.0, 48000.0, 9600);
        running<sample>     r(made<sample>(48000.0, 5.0));
        std::vector<sample> y(x.size());
        r.run(x.data(), y.data(), 4800);
        r.stage.set_design(made<sample>(48000.0, 0.0).design());
        r.run(x.data() + 4800, y.data() + 4800, 4800);
        double inside = 0.0;
        for (std::size_t i = 2401; i < 4800; ++i) {
            inside = std::max(inside, std::fabs(static_cast<double>(y[i]) - static_cast<double>(y[i - 1])));
        }
        const double across = std::fabs(static_cast<double>(y[4800]) - static_cast<double>(y[4799]));
        std::printf("[ shifter ] the largest step while shifted %.4f, across the switch %.4f\n", inside, across);
        EXPECT_LT(inside, 0.132);
        EXPECT_GT(across, inside);

        // The switch back written over the first half, whose frames are read: GCC 13's TSan
        // build reads a new vector's first element as a null dereference.
        const double last = static_cast<double>(y[9599]);
        r.stage.set_design(made<sample>(48000.0, 5.0).design());
        r.run(x.data(), y.data(), 4800);
        const double back = std::fabs(static_cast<double>(y[0]) - last);
        std::printf("[ shifter ] across the switch back %.4f\n", back);
        EXPECT_GT(back, inside);
    }

} // namespace
