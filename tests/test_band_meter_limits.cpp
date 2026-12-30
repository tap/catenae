/// @file test_band_meter_limits.cpp
/// @brief What the band meter reads and what its card's limits say: a tone against the closed form, how
/// a level rises and falls and how late a band is, noise through one section and three, a held band, a
/// long time constant's dead band, and a value that is not finite (include/catenae/band_meter.h).
//
// Copyright 2026 Timothy Place
//
// A line that opens "[ band meter ]" is a number requirements/band_meter.sdoc quotes. What takes tens
// of seconds of signal runs on the hosted legs alone.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "band_meter_support.h"
#include "catenae/filter_bank.h"
#include "catenae/pink_noise.h"
#include "filter_bank_support.h"

namespace {

    using band_meter_support::band_meter;
    using band_meter_support::band_meter_spec;
    using band_meter_support::k_1k;
    using band_meter_support::meter_rig;
    using band_meter_support::power_decibels;
    using band_meter_support::tone_of;
    using filter_bank_support::band_fit;
    using filter_bank_support::bits_of;
    using filter_bank_support::count;
    using filter_bank_support::name_of;
    using filter_bank_support::noise_of;
    using filter_bank_support::octaves;
    using filter_bank_support::sized;
    using filter_bank_support::third_octaves;

    template <typename S>
    class band_meter_readings : public ::testing::Test {};
    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(band_meter_readings, formats, );

    /// Runs `check` over one, two and three sections, or over the one a board has time for.
    template <typename Check>
    void at_each_count(const Check& check) {
        check(std::integral_constant<std::size_t, 1>{});
        if constexpr (!filter_bank_support::emulated) {
            check(std::integral_constant<std::size_t, 2>{});
            check(std::integral_constant<std::size_t, 3>{});
        }
    }


    // --- A tone ----------------------------------------------------------------------------------

    /// A tone of amplitude 0.5 at 1 kHz over the 31 third-octaves, read after 3 s (a board: 1.25 s) of F: the
    /// band at 1 kHz and the two either side against half its square through each band's closed form.
    template <typename S, std::size_t Sections>
    void reads_a_tone() {
        using meter_t           = band_meter<S, 1, 31, Sections>;
        const auto         spec = third_octaves<S>();
        meter_rig<meter_t> mine({spec, S(6000)});
        const double       f = static_cast<double>(spec.bands.centre[k_1k]);
        mine.show(tone_of<S>(f, 0.5, sized<std::size_t>(144000, 60000)));
        const auto& got   = mine.latest();
        double      worst = 0.0;
        for (std::size_t b = k_1k - 2; b <= k_1k + 2; ++b) {
            const auto   form = filter_bank_support::form_of(spec.bands.centre[b], spec.bands.q[b], band_fit::edges);
            const double gain = static_cast<double>(form.gain(Sections, static_cast<long double>(f)));
            worst = std::max(worst, std::fabs(power_decibels(static_cast<double>(got[b]) / (0.125 * gain * gain))));
        }
        const double here = power_decibels(static_cast<double>(got[k_1k]));
        std::printf("[ band meter ] tone: %s, %lu section(s): a tone of amplitude 0.5 at 1 kHz reads %.4f dB in its "
                    "band, half its square being -9.0309; the five bands about it within %.4f dB of the closed form\n",
                    name_of<S>(), count(Sections), here, worst);
        EXPECT_NEAR(here, -9.0309, 0.001);
        EXPECT_LT(worst, 0.003);
        EXPECT_NEAR(static_cast<double>(meter_t::decibels(got[k_1k])), here, 1e-5);
    }

    // @relation(CAT-BAND-METER-013, scope=function)
    TYPED_TEST(band_meter_readings, AToneReadsHalfItsSquareInItsBand) {
        at_each_count([](auto sections) { reads_a_tone<TypeParam, sections.value>(); });
    }


    // --- How a level rises and falls -------------------------------------------------------------

    /// Every result of a meter of one band over a tone of amplitude 1 at `f`, `frames` of it from frame 0,
    /// made 4,800 frames at a time, since a board holds no long signal.
    template <typename Meter, typename S = typename Meter::input_port::value_type>
    std::vector<typename Meter::result_type> tone_results(meter_rig<Meter>& mine, S f, std::size_t frames) {
        std::vector<typename Meter::result_type> all;
        for (std::size_t at = 0; at < frames; at += 4800) {
            const double phase = std::fmod(static_cast<double>(f) * static_cast<double>(at), 1.0);
            for (const auto& r :
                 mine.results(tone_of<S>(static_cast<double>(f), 1.0, 4800, phase), {Meter::hop_frames})) {
                all.push_back(r);
            }
        }
        return all;
    }

    /// One third-octave band at 1 kHz at 48 kHz: its tone from rest for ten time constants of `seconds`,
    /// then silence for one.
    template <typename S>
    void rises_and_falls(const char* weighting, double seconds, double starts, double falls) {
        constexpr std::size_t hop = 48;
        using meter_t             = band_meter<S, 1, 1, 1, hop>;
        const auto         tau    = static_cast<std::size_t>(seconds * 48000.0);
        const auto         spec   = filter_bank_support::one_band<S>(1000.0, 4.3334, band_fit::centre);
        meter_rig<meter_t> mine({spec, static_cast<S>(tau)});
        const auto         rise = tone_results(mine, spec.bands.centre[0], tau * 10);
        const auto         fall = mine.results(std::vector<S>(tau, S{0}), {hop});
        const double       top  = static_cast<double>(rise.back()[0]);
        // The first result from which every later one is within 0.1 dB of the last.
        std::size_t settled = 0;
        for (std::size_t r = 0; r < rise.size(); ++r) {
            if (std::fabs(power_decibels(static_cast<double>(rise[r][0]) / top)) > 0.1) {
                settled = r + 2;
            }
        }
        const double at   = static_cast<double>(settled * hop) / 48000.0;
        const double down = -power_decibels(static_cast<double>(fall.back()[0]) / top);
        // At one time constant a level that rises is 1 - 1/e of its last, by an exponential.
        const double one = static_cast<double>(rise[tau / hop - 1][0]) / top;
        std::printf(
            "[ band meter ] ballistics: %s, %s, %.3f s: a tone that starts is within 0.1 dB of its reading "
            "after %.3f s and at %.4f of it after a time constant (an exponential 0.6321); one that stops falls "
            "%.3f dB in a time constant (an exponential 4.343)\n",
            name_of<S>(), weighting, seconds, at, one, down);
        EXPECT_NEAR(at, starts, 0.0011);
        EXPECT_NEAR(down, falls, 0.001);
        EXPECT_NEAR(one, 1.0 - std::exp(-1.0), 0.02);
    }

    // @relation(CAT-BAND-METER-013, scope=function)
    TYPED_TEST(band_meter_readings, ALevelRisesAndFallsAsItsWeightingDoes) {
        rises_and_falls<TypeParam>("F", 0.125, 0.475, 4.319);
        if constexpr (!filter_bank_support::emulated) {
            rises_and_falls<TypeParam>("S", 1.0, 3.783, 4.340);
        }
    }

    /// How late the 20 Hz band's level is: the frames by which its rise and its fall say that a tone at its
    /// centre started and stopped late, beside the band's delay there.
    template <std::size_t Sections>
    void follows_its_band(double stated, double longest, double started, double stopped) {
        using meter_t                                   = band_meter<double, 1, 1, Sections, 48>;
        const auto                                 list = third_octaves<double>();
        const catenae::filter_bank_spec<double, 1> spec = {{{list.bands.centre[0]}, {list.bands.q[0]}},
                                                           band_fit::edges};
        const double                               time = 96000.0;
        meter_rig<meter_t>                         mine({spec, time});
        const catenae::band_section<double>* const words = mine.meter().design().bank().data();
        const auto                                 f     = static_cast<long double>(list.bands.centre[0]);
        const double delay = static_cast<double>(filter_bank_support::delay_of(words, Sections, f));
        const auto   edge  = filter_bank_support::edges_of(list.bands.centre[0], list.bands.q[0]);
        double       most  = 0.0;
        for (std::size_t i = 0; i <= 256; ++i) {
            const long double at = edge[0] + (edge[1] - edge[0]) * static_cast<long double>(i) / 256.0L;
            most = std::max(most, static_cast<double>(filter_bank_support::delay_of(words, Sections, at)));
        }
        // A level under a tone from frame 0 is (1 - exp(-(t - late) / T)) / 2 long after its band has risen,
        // and falls as exp(-(t - late) / T) long after it has fallen. Each is read a time constant on, as
        // the mean over one period of the tone, whose square ripples at twice its frequency.
        constexpr std::size_t half   = 25; // results either side: 2,400 frames, the period being 2,406
        constexpr std::size_t at     = 96000 / 48;
        const auto            rise   = tone_results(mine, list.bands.centre[0], 96000 * sized<std::size_t>(8, 5));
        const auto            fall   = mine.results(std::vector<double>(96000 + 48 * half, 0.0), {48});
        const auto            around = [](const auto& results, std::size_t middle) {
            double sum = 0.0;
            for (std::size_t r = middle - half; r < middle + half; ++r) {
                sum += results[r][0];
            }
            return sum / static_cast<double>(2 * half);
        };
        const double then = (static_cast<double>(at) + 0.5) * 48.0;
        const double up   = then + time * std::log(1.0 - 2.0 * around(rise, at));
        const double down = then + time * std::log(around(fall, at) / around(rise, rise.size() - half));
        std::printf(
            "[ band meter ] late: the 20 Hz third-octave at 48 kHz, %lu section(s): its delay is %.0f frames at "
            "its centre and at most %.0f across its pass band; its level rises as if a tone at its centre had "
            "started %.0f frames later and falls as if it had stopped %.0f later, %.0f on the mean\n",
            count(Sections), delay, most, up, down, 0.5 * (up + down));
        EXPECT_NEAR(delay, stated, 0.5);
        EXPECT_NEAR(most, longest, 0.5);
        // A board's shorter tone has not all of its level when it stops, which a fall reads as sooner.
        EXPECT_NEAR(up, started, 1.0);
        EXPECT_NEAR(down, stopped, sized(1.0, 30.0));
        EXPECT_NEAR(0.5 * (up + down), delay, 0.03 * delay) << "the two stand either side of its delay";
    }

    // @relation(CAT-BAND-METER-014, scope=function)
    TEST(band_meter_limits, AReadingIsLateByWhatItsBandIs) {
        follows_its_band<1>(3318, 3329, 5054, 1658);
        if constexpr (!filter_bank_support::emulated) {
            follows_its_band<2>(4693, 6134, 5829, 3526);
            follows_its_band<3>(6637, 10060, 7697, 5548);
        }
    }

#ifndef CATENAE_TEST_EMULATED // tens of seconds of signal through 31 bands

    // --- Noise -----------------------------------------------------------------------------------

    /// The mean of every result of a meter over `x` after its first five seconds at `hz`.
    template <typename Meter>
    std::array<double, Meter::bands> mean_reading(meter_rig<Meter>& mine, const std::vector<double>& x, double hz) {
        std::array<double, Meter::bands> sum{};
        const std::size_t                skip  = static_cast<std::size_t>(5.0 * hz) / Meter::hop_frames;
        std::size_t                      taken = 0;
        for (const auto& r : mine.results(x, {Meter::hop_frames})) {
            if (++taken > skip) {
                for (std::size_t b = 0; b < sum.size(); ++b) {
                    sum[b] += r[b];
                }
            }
        }
        for (double& v : sum) {
            v /= static_cast<double>(taken - skip);
        }
        return sum;
    }

    /// `seconds` of catenae's pink noise at `hz`.
    std::vector<double> pink_of(double seconds, double hz) {
        using pink_t    = catenae::pink_noise<double, 1>;
        const auto pink = pink_t::from_spec(catenae::pink_noise_spec{});
        EXPECT_TRUE(pink.has_value());
        std::vector<double> x(static_cast<std::size_t>(seconds * hz));
        pink_t::state       st{};
        pink->reset(st);
        pink->generate(st, x);
        return x;
    }

    /// White noise at 48 kHz for 60 s and pink for 120, over the 31 third-octaves with time weighting S:
    /// the 1 kHz band against a brick wall between its edges, and how far apart the 24 bands from 50 Hz to
    /// 10 kHz read.
    template <std::size_t Sections>
    void reads_noise(const std::vector<double>& white, const std::vector<double>& pink, double over, double apart) {
        using meter_t           = band_meter<double, 1, 31, Sections>;
        const auto         spec = third_octaves<double>();
        meter_rig<meter_t> mine({spec, 48000.0});
        const auto         got    = mean_reading(mine, white, 48000.0);
        double             square = 0.0;
        for (const double v : white) {
            square += v * v;
        }
        square /= static_cast<double>(white.size());
        const auto   edge = filter_bank_support::edges_of(spec.bands.centre[k_1k], spec.bands.q[k_1k]);
        const double wall = square * 2.0 * static_cast<double>(edge[1] - edge[0]);
        const double high = power_decibels(got[k_1k] / wall);
        // The Butterworth's noise bandwidth over its width: (pi / 2N) / sin(pi / 2N).
        const double half   = filter_bank_support::pi / (2.0 * static_cast<double>(Sections));
        const double theory = power_decibels(half / std::sin(half));
        mine.reset();
        const auto   even  = mean_reading(mine, pink, 48000.0);
        const auto   least = *std::min_element(even.begin() + 4, even.begin() + 28);
        const auto   most  = *std::max_element(even.begin() + 4, even.begin() + 28);
        const double span  = power_decibels(most / least);
        std::printf(
            "[ band meter ] noise: %lu section(s): white noise reads %.3f dB over the power between the 1 kHz "
            "band's edges, a Butterworth's noise bandwidth being %.3f dB over its width; pink noise reads within "
            "%.3f dB in the 24 bands from 50 Hz to 10 kHz\n",
            count(Sections), high, theory, span);
        EXPECT_NEAR(high, over, 0.002);
        EXPECT_NEAR(high, theory, 0.12);
        EXPECT_NEAR(span, apart, 0.002);
    }

    // @relation(CAT-BAND-METER-015, scope=function)
    TEST(band_meter_limits, ALowOrderReadsNoiseFromOutsideItsEdges) {
        const std::vector<double> white = noise_of<double>(48000 * 60, 41, 1.0);
        const std::vector<double> pink  = pink_of(120.0, 48000.0);
        reads_noise<1>(white, pink, 1.902, 0.269);
        reads_noise<2>(white, pink, 0.465, 0.203);
        reads_noise<3>(white, pink, 0.211, 0.208);
    }

    /// Pink noise at 44.1 kHz for 120 s: how far under the middle band the held one, the last, reads.
    template <std::size_t Sections, std::size_t Bands>
    void reads_a_held_band_low(const catenae::filter_bank_spec<double, Bands>& spec, const std::vector<double>& pink,
                               double low) {
        meter_rig<band_meter<double, 1, Bands, Sections>> mine({spec, 44100.0});
        const auto                                        got   = mean_reading(mine, pink, 44100.0);
        const double                                      under = -power_decibels(got[Bands - 1] / got[Bands / 2]);
        std::printf(
            "[ band meter ] held: %lu bands at 44.1 kHz, %lu section(s): over 120 s of pink noise the held band "
            "reads %.2f dB under the middle one\n",
            count(Bands), count(Sections), under);
        EXPECT_NEAR(under, low, 0.006);
    }

    // @relation(CAT-BAND-METER-016, CAT-FILTER-BANK-DESIGN-024, scope=function)
    TEST(band_meter_limits, AHeldBandReadsPinkNoiseLow) {
        const std::vector<double> pink = pink_of(120.0, 44100.0);
        reads_a_held_band_low<1>(third_octaves<double>(44100.0), pink, 0.73);
        reads_a_held_band_low<3>(third_octaves<double>(44100.0), pink, 0.67);
        reads_a_held_band_low<1>(octaves<double>(44100.0), pink, 0.62);
        reads_a_held_band_low<3>(octaves<double>(44100.0), pink, 0.29);
    }


    // --- A long time constant --------------------------------------------------------------------

    /// A level's step alone in float, `m += (y^2 - m) a`, from `from` until it moves no more under one
    /// square: how far over that square it stands, in dB.
    double stands(float a, float square, float from) {
        float m = from;
        for (std::uint64_t was = ~std::uint64_t{0}; was != bits_of(m);) {
            was = bits_of(m);
            m += (square - m) * a;
        }
        return power_decibels(static_cast<double>(m) / static_cast<double>(square));
    }

    /// The meter in `S` over a tone at a quarter of the rate and an eighth of a turn, whose square is the
    /// same every frame, for ten time constants of `frames`: its reading.
    template <typename S>
    double steady_reading(double frames, double peak) {
        meter_rig<band_meter<S, 1, 1, 1, 4096>> mine(
            {{{{S(0.25)}, {S(4.3334)}}, band_fit::centre}, static_cast<S>(frames)});
        const std::vector<S> x = tone_of<S>(0.25, peak, 4096, 0.125);
        for (double n = 0.0; n < 10.0 * frames; n += 4096.0) {
            mine.show(x);
        }
        return static_cast<double>(mine.latest()[0]);
    }

    // @relation(CAT-BAND-METER-017, scope=function)
    TEST(band_meter_limits, ALongTimeConstantStopsShortInFloat) {
        struct row {
            double frames;
            double under; // how far under a square a level that rose stops, dB, and over one that fell
            double over;
        };
        for (const row& r :
             {row{48000.0, 0.0124, 0.0124}, row{524288.0, 0.1336, 0.1379}, row{1048576.0, 0.2633, 0.2803}}) {
            const auto a = catenae::band_meter_design<float, 1>::coefficient_of(static_cast<float>(r.frames));
            ASSERT_TRUE(a.has_value());
            double rose = 0.0;
            double fell = 0.0;
            for (int i = 0; i < 256; ++i) {
                // An odd last place, so that no square is one a level reaches by an even step.
                const float square = 0.25F * (1.0F + static_cast<float>(i) / 256.0F) + 0x1p-24F;
                rose               = std::min(rose, stands(*a, square, 0.0F));
                fell               = std::max(fell, stands(*a, square, 4.0F * square));
            }
            double apart = 0.0;
            for (const double peak : {0.7, 0.735}) {
                apart = std::min(apart, power_decibels(steady_reading<float>(r.frames, peak)
                                                       / steady_reading<double>(r.frames, peak)));
            }
            std::printf("[ band meter ] dead band: a time constant of %.0f frames in float: a level that rose to a "
                        "square that does not move stops up to %.4f dB under it, and one that fell %.4f over; through "
                        "the meter, float reads up to %.4f dB under double\n",
                        r.frames, -rose, fell, -apart);
            EXPECT_NEAR(-rose, r.under, 0.0001);
            EXPECT_NEAR(fell, r.over, 0.0001);
            EXPECT_LT(-apart, r.under * 1.05);
            EXPECT_GT(-apart, r.under * 0.5) << "the meter's levels are held as the step alone is";
        }
    }

#endif // CATENAE_TEST_EMULATED


    // --- Not finite ------------------------------------------------------------------------------

    // @relation(CAT-BAND-METER-018, scope=function)
    TYPED_TEST(band_meter_readings, AValueThatIsNotFiniteStaysInItsChannelUntilAReset) {
        using sample      = TypeParam;
        using limits      = std::numeric_limits<sample>;
        using meter_t     = band_meter<sample, 2, 10, 1, 16>;
        const auto finite = [](const meter_rig<meter_t>& mine, std::size_t channel) {
            std::size_t n = 0;
            for (std::size_t b = 0; b < 10; ++b) {
                n += std::isfinite(mine.latest()[b * 2 + channel]) ? 1U : 0U;
            }
            return n;
        };
        const std::vector<sample> calm = noise_of<sample>(65 * 2, 43);
        // The last is finite and so is every band's output; its square is not in some of them.
        const sample large = std::sqrt(limits::max()) * 64;
        for (const sample bad : {limits::quiet_NaN(), limits::infinity(), large}) {
            meter_rig<meter_t> mine({octaves<sample>(), sample{600}});
            mine.show(calm);
            EXPECT_EQ(finite(mine, 0) + finite(mine, 1), 20U);
            const std::array<sample, 2> once = {bad, sample{0}};
            mine.show(once.data(), 1); // one frame, its first channel not finite
            mine.show(calm);
            const std::size_t left = finite(mine, 0);
            if (std::isfinite(bad)) {
                EXPECT_LT(left, 10U) << "a reading of its channel is not finite";
            }
            else {
                EXPECT_EQ(left, 0U) << "no reading of its channel is finite";
            }
            EXPECT_EQ(finite(mine, 1), 10U) << "the other channel's are";
            mine.meter().set_design(meter_rig<meter_t>({octaves<sample>(), sample{60}}).meter().design());
            for (int again = 0; again < 20; ++again) {
                mine.show(calm);
            }
            EXPECT_EQ(finite(mine, 0), left) << "a new design does not clear it, nor does time";
            mine.reset();
            mine.show(calm);
            EXPECT_EQ(finite(mine, 0) + finite(mine, 1), 20U) << "a reset does";
        }
    }

} // namespace
