/// @file test_loudness.cpp
/// @brief The loudness meter's contract and its K-weighting's (include/catenae/loudness_meter.h,
/// loudness_design.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "analyzer_support.h"
#include "catenae/biquad.h"
#include "catenae/check.h"
#include "catenae/loudness_design.h"
#include "catenae/loudness_meter.h"
#include "catenae/tap.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"
#include "catenae_test/harness.h"
#include "loudness.h"

namespace {

    template <typename T>
    class loudness : public ::testing::Test {};

    using floating = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(loudness, floating, );

    constexpr double k_pi = 3.141592653589793;

    /// BS.1770-4 Tables 1 and 2, as printed.
    constexpr double k_tables[2][5] = {
        {1.53512485958697, -2.69169618940638, 1.19839281085285, -1.69065929318241, 0.73248077421585},
        {1.0, -2.0, 1.0, -1.99004745483398, 0.99007225036621},
    };

    /// The cascade's response at `hz`, rows in double.
    template <typename Rows>
    std::complex<double> response(const Rows& rows, double hz, double rate) {
        const std::complex<double> z = std::polar(1.0, -2.0 * k_pi * hz / rate);
        std::complex<double>       r = 1.0;
        for (const auto& c : rows) {
            r *= (double(c[0]) + double(c[1]) * z + double(c[2]) * z * z)
                 / (1.0 + double(c[3]) * z + double(c[4]) * z * z);
        }
        return r;
    }

    // @relation(CAT-K-WEIGHTING-001, scope=function)
    TYPED_TEST(loudness, KWeightingIsTheTablesCarriedToTheRate) {
        using sample    = TypeParam;
        using k         = catenae::k_weighting_design<sample>;
        const auto at48 = k::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(at48.has_value());
        for (std::size_t s = 0; s < 2; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                EXPECT_EQ(at48->table()[s][j], static_cast<sample>(k_tables[s][j])) << s << ", " << j;
            }
        }

        // Each section's f0, read back from its coefficients at any rate, is the shelf's 1681.974
        // Hz and the high-pass's 38.13547 Hz: the transform pre-warped at f0.
        struct row_at {
            double rate;
            double in_double; // the card's
            double in_float;
        };

        for (const row_at r :
             {row_at{8000.0, 0.287, 0.287}, row_at{16000.0, 0.066, 0.066}, row_at{22050.0, 0.031, 0.031},
              row_at{32000.0, 0.0104, 0.0104}, row_at{44100.0, 0.0016, 0.0049}, row_at{96000.0, 0.0063, 0.028},
              row_at{192000.0, 0.0078, 0.015}}) {
            const auto d = k::from_spec(catenae::loudness_spec{r.rate});
            ASSERT_TRUE(d.has_value()) << r.rate;
            if constexpr (std::is_same<sample, double>::value) {
                const double f0[] = {1681.9744509555323, 38.13547087611305};
                for (std::size_t s = 0; s < 2; ++s) {
                    const auto&  c  = d->table()[s];
                    const double kk = std::sqrt((1.0 + c[3] + c[4]) / (1.0 - c[3] + c[4]));
                    EXPECT_NEAR(r.rate * std::atan(kk) / k_pi, f0[s], 1e-6) << r.rate << ", section " << s;
                }
            }
            // Against the 48 kHz response from 20 Hz to 20 kHz, or 0.45 of the rate: the card's.
            double worst = 0.0;
            for (int i = 0; i <= 2000; ++i) {
                const double hz = 20.0 * std::pow(1000.0, double(i) / 2000.0);
                if (hz > 0.45 * r.rate) {
                    break;
                }
                const double dev = 20.0
                                   * std::log10(std::abs(response(d->table(), hz, r.rate))
                                                / std::abs(response(k_tables, hz, 48000.0)));
                worst = std::fabs(dev) > std::fabs(worst) ? dev : worst;
            }
            const double bound = std::is_same<sample, float>::value ? r.in_float : r.in_double;
            EXPECT_LE(std::fabs(worst), bound) << r.rate;
            EXPECT_GE(std::fabs(worst), 0.5 * r.in_double) << r.rate;
        }
        // BS.1770-4's reference: 997 Hz through the 48 kHz filter is +0.691 dB, which -0.691 cancels;
        // its group delay there, the design's nominal latency, is -1.31 frames.
        EXPECT_NEAR(20.0 * std::log10(std::abs(response(at48->table(), 997.0, 48000.0))), 0.691, 0.0005);
        EXPECT_NEAR(at48->latency().nominal, -1.307f, 0.001f);
    }

    // The example's ROM table is from_spec()'s, its rows bit for bit, its latency within a float ulp and
    // its tails within a frame where another libm rounds otherwise.
    // @relation(CAT-K-WEIGHTING-001, scope=function)
    TEST(k_weighting, ExampleTableIsTheStandards) {
        const auto made = catenae::k_weighting_design<float>::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(made.has_value());
        const auto& rom = example::k_weighting_48k;
        EXPECT_TRUE(analyzer_test::same_bits(rom.table(), made->table()));
        EXPECT_NEAR(rom.latency().nominal, made->latency().nominal, 2e-7f);
        EXPECT_NEAR(rom.latency().deviation, made->latency().deviation, 3e-7f);
        EXPECT_LE(rom.tail_frames(), made->tail_frames() + 1);
        EXPECT_GE(rom.tail_frames() + 1, made->tail_frames());
        EXPECT_LE(rom.practical_tail_frames(), made->practical_tail_frames() + 1);
        EXPECT_GE(rom.practical_tail_frames() + 1, made->practical_tail_frames());
        EXPECT_NEAR(rom.flush_residue() / made->flush_residue(), 1.0f, 1e-6f);
    }

    // @relation(CAT-K-WEIGHTING-002, scope=function)
    TYPED_TEST(loudness, KWeightingRejectsWhatItsCardNames) {
        using sample = TypeParam;
        using k      = catenae::k_weighting_design<sample>;
        for (const double rate :
             {0.0, -48000.0, std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity()}) {
            const auto d = k::from_spec(catenae::loudness_spec{rate});
            ASSERT_FALSE(d.has_value()) << rate;
            EXPECT_EQ(d.error(), catenae::status::invalid_argument) << rate;
        }
        // The shelf's f0 within min_frequency of Nyquist, and the high-pass's below it.
        const double low  = 1681.9744509555323 / (0.5 - catenae::min_frequency<sample>);
        const double high = 38.13547087611305 / catenae::min_frequency<sample>;
        EXPECT_EQ(k::from_spec(catenae::loudness_spec{std::floor(low)}).error(), catenae::status::out_of_range);
        EXPECT_TRUE(k::from_spec(catenae::loudness_spec{std::ceil(low)}).has_value());
        EXPECT_TRUE(k::from_spec(catenae::loudness_spec{std::floor(high)}).has_value());
        EXPECT_EQ(k::from_spec(catenae::loudness_spec{std::ceil(high)}).error(), catenae::status::out_of_range);
        if constexpr (std::is_same<sample, float>::value) {
            EXPECT_DOUBLE_EQ(std::floor(high), 381354.0);
            EXPECT_DOUBLE_EQ(std::ceil(low), 3365.0);
        }
    }

    /// A sine of `hz` in one period's worth of frames that repeat at `rate`: computed once in
    /// double, so a stream of minutes takes no sine per frame (and none in software double).
    std::vector<double> cycle_of(double hz, double rate) {
        std::size_t n = 1;
        while (std::fabs(double(n) * hz / rate - std::round(double(n) * hz / rate)) > 1e-9) {
            ++n;
        }
        std::vector<double> v(n);
        for (std::size_t i = 0; i < n; ++i) {
            v[i] = std::sin(2.0 * k_pi * hz * double(i) / rate);
        }
        return v;
    }

    /// One piece of a test signal: `seconds` of the 1 kHz tone, each channel at its dBFS peak
    /// (minus infinity for silence).
    template <std::size_t Ch>
    struct piece {
        double                 seconds;
        std::array<double, Ch> dbfs;
    };

    template <std::size_t Ch>
    piece<Ch> all_at(double seconds, double dbfs) {
        piece<Ch> p{seconds, {}};
        for (double& d : p.dbfs) {
            d = dbfs;
        }
        return p;
    }

    constexpr double k_silence = -std::numeric_limits<double>::infinity();

    /// `k` frames from `x` into the meter, `frame` of them before: each hop's end is a call's end,
    /// so `at(frame, result)` sees every result.
    template <typename M, typename At>
    void analyze_by_hops(const M& meter, typename M::state& st, const typename M::value_type* x, std::size_t k,
                         std::size_t frame, std::uint32_t& seen, At& at) {
        constexpr std::size_t ch   = M::input_port::channels;
        std::size_t           done = 0;
        while (done < k) {
            const std::size_t to_hop = M::hop_frames - (frame + done) % M::hop_frames;
            const std::size_t m      = k - done < to_hop ? k - done : to_hop;
            meter.analyze(st, catenae::span<const typename M::value_type>(x + done * ch, m * ch));
            done += m;
            if (meter.results_ready(st) != seen) {
                seen = meter.results_ready(st);
                at(frame + done, meter.result(st));
            }
        }
    }

    /// Each channel's period of a piece's tone in the meter's own type: the float tone times the
    /// channel's gain, the product the stream once took per frame, so the bits are the same; a
    /// fixed-point meter's rounded in its format. A stream takes no double, nor a float in fixed
    /// point, per frame.
    template <typename M>
    std::vector<std::vector<typename M::value_type>> tone_of(const piece<M::input_port::channels>& p,
                                                             const std::vector<double>&            period) {
        using value                        = typename M::value_type;
        constexpr std::size_t           ch = M::input_port::channels;
        std::vector<std::vector<value>> cycles(ch, std::vector<value>(period.size()));
        for (std::size_t c = 0; c < ch; ++c) {
            const double g = std::isinf(p.dbfs[c]) ? 0.0 : std::pow(10.0, p.dbfs[c] / 20.0);
            for (std::size_t i = 0; i < period.size(); ++i) {
                if constexpr (std::is_integral<value>::value) {
                    using format     = typename M::input_port::format;
                    const double fs  = std::ldexp(1.0, catenae::format_traits<format>::fraction_bits);
                    const double top = static_cast<double>(std::numeric_limits<value>::max());
                    const double r   = std::round(g * period[i] * fs);
                    cycles[c][i]     = static_cast<value>(r > top ? top : (r < -top ? -top : r));
                }
                else {
                    cycles[c][i] = static_cast<value>(g) * static_cast<value>(period[i]);
                }
            }
        }
        return cycles;
    }

    /// Streams `pieces` through `meter` from `st` in calls of 241 frames, calling `at(frame,
    /// result)` at each hop's end. Nothing is stored but a call's frames.
    template <typename M, typename At>
    void stream(const M& meter, typename M::state& st, double rate,
                const std::vector<piece<M::input_port::channels>>& pieces, At at) {
        using value                      = typename M::value_type;
        constexpr std::size_t     ch     = M::input_port::channels;
        const std::vector<double> period = cycle_of(1000.0, rate);
        std::vector<value>        buf(241 * ch);
        std::size_t               frame = 0;
        std::uint32_t             seen  = meter.results_ready(st);
        for (const auto& p : pieces) {
            const auto                            n      = static_cast<std::size_t>(std::llround(p.seconds * rate));
            const std::vector<std::vector<value>> cycles = tone_of<M>(p, period);
            for (std::size_t done = 0; done < n;) {
                const std::size_t k = n - done < 241 ? n - done : 241;
                for (std::size_t f = 0; f < k; ++f) {
                    for (std::size_t c = 0; c < ch; ++c) {
                        buf[f * ch + c] = cycles[c][(frame + f) % period.size()];
                    }
                }
                analyze_by_hops(meter, st, buf.data(), k, frame, seen, at);
                frame += k;
                done += k;
            }
        }
    }

    /// The meter's state, at rest.
    template <typename M>
    std::unique_ptr<typename M::state> rested() {
        return std::make_unique<typename M::state>(typename M::state{});
    }

    template <typename R>
    double lufs_of(R power) {
        return static_cast<double>(catenae::loudness_meter<R, 1, 1, 1>::lufs(power));
    }

    // @relation(CAT-LOUDNESS-001, scope=function)
    TYPED_TEST(loudness, PowersAreTheKWeightedSums) {
        using sample               = TypeParam;
        constexpr std::size_t ch   = 3;
        constexpr std::size_t hop  = 40;
        constexpr std::size_t step = 2; // hops
        using meter_t              = catenae::loudness_meter<sample, ch, hop, step>;
        const auto design          = catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(design.has_value());
        const typename meter_t::weights_type weights = {sample(1), sample(0.5), sample(1.41)};
        const meter_t                        meter   = meter_t::from_table(*design, weights);
        // The reference: the biquad stage over the input, then the card's sums written out.
        const auto                                     in = analyzer_test::noise<sample>(ch * hop * 75, 29);
        std::vector<sample>                            y(in.size());
        catenae::biquad<sample, ch, 2>                 filter{*design};
        typename catenae::biquad<sample, ch, 2>::state fs{};
        catenae::no_workspace                          ws{};
        filter.run(fs, ws, catenae::span<const sample>(in), catenae::span<sample>(y));
        std::vector<sample> per_hop;
        for (std::size_t h = 0; h * hop < in.size() / ch; ++h) {
            std::array<sample, ch> e{};
            for (std::size_t f = h * hop; f < (h + 1) * hop; ++f) {
                for (std::size_t c = 0; c < ch; ++c) {
                    e[c] += y[f * ch + c] * y[f * ch + c];
                }
            }
            sample q = 0;
            for (std::size_t c = 0; c < ch; ++c) {
                q += weights[c] * e[c];
            }
            per_hop.push_back(q);
        }
        const auto window = [&](std::size_t h, std::size_t hops) {
            sample s = 0;
            for (std::size_t back = hops; back-- > 0;) {
                s += h >= back ? per_hop[h - back] : sample(0);
            }
            return s / static_cast<sample>(hop * hops);
        };
        for (const std::size_t largest : {std::size_t{1}, std::size_t{17}, hop}) {
            const auto got = analyzer_test::results_of(meter, in, largest, 19);
            ASSERT_EQ(got.size(), per_hop.size());
            for (std::size_t h = 0; h < got.size(); ++h) {
                EXPECT_TRUE(analyzer_test::same_bits(got[h].momentary, window(h, 4 * step))) << h << ", " << largest;
                EXPECT_TRUE(analyzer_test::same_bits(got[h].short_term, window(h, 30 * step))) << h << ", " << largest;
            }
        }
        EXPECT_TRUE(catenae_test::splitting_is_bit_exact(catenae::tap<ch, meter_t>{meter}));
    }

    /// The largest momentary, short-term and the last integrated readings of a stream, in LUFS.
    struct readings {
        double momentary;
        double short_term;
        double integrated;
    };

    template <typename M>
    readings read(const M& meter, double rate, const std::vector<piece<M::input_port::channels>>& pieces) {
        auto     st = rested<M>();
        readings r{-1e9, -1e9, -1e9};
        stream(meter, *st, rate, pieces, [&](std::size_t, const typename M::result_type& p) {
            r.momentary  = std::fmax(r.momentary, lufs_of(p.momentary));
            r.short_term = std::fmax(r.short_term, lufs_of(p.short_term));
            r.integrated = lufs_of(p.integrated);
        });
        return r;
    }

    // Tech 3341's Table 1, tests 1 to 6.
    // @relation(CAT-LOUDNESS-002, CAT-LOUDNESS-006, scope=function)
    TYPED_TEST(loudness, Tech3341SteadyAndGatedTones) {
        using sample = TypeParam;
        using stereo = catenae::loudness_meter<sample, 2, 960, 5>;
        const auto m = stereo::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(m.has_value());
        // 1 and 2: M, S and I of a steady tone; the integrated reads its bin's centre.
        for (const double level : {-23.0, -33.0}) {
            auto     st = rested<stereo>();
            readings last{};
            stream(*m, *st, 48000.0, {all_at<2>(20.0, level)}, [&](std::size_t, const typename stereo::result_type& p) {
                last = {lufs_of(p.momentary), lufs_of(p.short_term), lufs_of(p.integrated)};
            });
            EXPECT_NEAR(last.momentary, level, 0.1) << level;
            EXPECT_NEAR(last.short_term, level, 0.1) << level;
            EXPECT_NEAR(last.integrated, level, 0.002) << level; // the bin's centre
        }
        // 3 to 5: the relative gate.
        EXPECT_NEAR(read(*m, 48000.0, {all_at<2>(10, -36), all_at<2>(60, -23), all_at<2>(10, -36)}).integrated, -23.0,
                    0.1);
        EXPECT_NEAR(
            read(*m, 48000.0,
                 {all_at<2>(10, -72), all_at<2>(10, -36), all_at<2>(60, -23), all_at<2>(10, -36), all_at<2>(10, -72)})
                .integrated,
            -23.0, 0.1);
        EXPECT_NEAR(read(*m, 48000.0, {all_at<2>(20, -26), all_at<2>(20.1, -20), all_at<2>(20, -26)}).integrated, -23.0,
                    0.1);
        // 6: five channels, the surrounds weighed 1.41 (BS.1770-4 Table 3).
        using five        = catenae::loudness_meter<sample, 5, 960, 5>;
        const auto five_m = five::from_spec(catenae::loudness_spec{48000.0},
                                            {sample(1), sample(1), sample(1), sample(1.41), sample(1.41)});
        ASSERT_TRUE(five_m.has_value());
        EXPECT_NEAR(read(*five_m, 48000.0, {piece<5>{20.0, {-28, -28, -24, -30, -30}}}).integrated, -23.0, 0.1);
    }

    // Tests 9 and 12, the windows' readings constant once full.
    // @relation(CAT-LOUDNESS-002, scope=function)
    TYPED_TEST(loudness, Tech3341WindowsHoldTheirMean) {
        using sample = TypeParam;
        using stereo = catenae::loudness_meter<sample, 2, 960, 5>;
        const auto m = stereo::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(m.has_value());
        std::vector<piece<2>> nine;
        for (int i = 0; i < 5; ++i) {
            nine.push_back(all_at<2>(1.34, -20));
            nine.push_back(all_at<2>(1.66, -30));
        }
        auto st = rested<stereo>();
        stream(*m, *st, 48000.0, nine, [](std::size_t frame, const typename stereo::result_type& p) {
            if (frame >= 3 * 48000) {
                EXPECT_NEAR(lufs_of(p.short_term), -23.0, 0.1) << frame;
            }
        });
        std::vector<piece<2>> twelve;
        for (int i = 0; i < 25; ++i) {
            twelve.push_back(all_at<2>(0.18, -20));
            twelve.push_back(all_at<2>(0.22, -30));
        }
        st = rested<stereo>();
        stream(*m, *st, 48000.0, twelve, [](std::size_t frame, const typename stereo::result_type& p) {
            if (frame >= 48000) {
                EXPECT_NEAR(lufs_of(p.momentary), -23.0, 0.1) << frame;
            }
        });
    }

    // Tests 10, 11, 13 and 14, the windows' largest readings.
    // @relation(CAT-LOUDNESS-002, scope=function)
    TYPED_TEST(loudness, Tech3341LargestReadingsAtTwentyMilliseconds) {
        using sample = TypeParam;
        using stereo = catenae::loudness_meter<sample, 2, 960, 5>;
        const auto m = stereo::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(m.has_value());
        for (int i = 0; i < 20; ++i) {
            // 10 and 13, file by file: each segment from reset.
            const auto ten =
                read(*m, 48000.0, {all_at<2>(0.15 * i, k_silence), all_at<2>(3.0, -23), all_at<2>(1.0, k_silence)});
            EXPECT_NEAR(ten.short_term, -23.0, 0.1) << "test 10, " << i;
            const auto thirteen =
                read(*m, 48000.0, {all_at<2>(0.02 * i, k_silence), all_at<2>(0.4, -23), all_at<2>(1.0, k_silence)});
            EXPECT_NEAR(thirteen.momentary, -23.0, 0.1) << "test 13, " << i;
        }
        // 11 and 14, live: one stream, each segment's largest reading.
        std::vector<piece<2>> eleven;
        std::vector<piece<2>> fourteen;
        for (int i = 0; i < 20; ++i) {
            eleven.push_back(all_at<2>(0.15 * i, k_silence));
            eleven.push_back(all_at<2>(3.0, -38.0 + i));
            eleven.push_back(all_at<2>(3.0 - 0.15 * i, k_silence));
            fourteen.push_back(all_at<2>(0.02 * i, k_silence));
            fourteen.push_back(all_at<2>(0.4, -38.0 + i));
            fourteen.push_back(all_at<2>(0.4 - 0.02 * i, k_silence));
        }
        std::array<double, 20> largest{};
        largest.fill(-1e9);
        auto st = rested<stereo>();
        stream(*m, *st, 48000.0, eleven, [&](std::size_t frame, const typename stereo::result_type& p) {
            const std::size_t segment = (frame - 1) / (6 * 48000);
            if (segment < 20) {
                largest[segment] = std::fmax(largest[segment], lufs_of(p.short_term));
            }
        });
        for (int i = 0; i < 20; ++i) {
            EXPECT_NEAR(largest[std::size_t(i)], -38.0 + i, 0.1) << "test 11, " << i;
        }
        largest.fill(-1e9);
        st = rested<stereo>();
        stream(*m, *st, 48000.0, fourteen, [&](std::size_t frame, const typename stereo::result_type& p) {
            const std::size_t segment = (frame - 1) / (48000 * 4 / 5);
            if (segment < 20) {
                largest[segment] = std::fmax(largest[segment], lufs_of(p.momentary));
            }
        });
        for (int i = 0; i < 20; ++i) {
            EXPECT_NEAR(largest[std::size_t(i)], -38.0 + i, 0.1) << "test 14, " << i;
        }
    }

    // Tests 1 and 2 at 44.1 and 96 kHz.
    // @relation(CAT-LOUDNESS-002, scope=function)
    TYPED_TEST(loudness, Tech3341AtOtherRates) {
        using sample = TypeParam;
        using at441  = catenae::loudness_meter<sample, 2, 882, 5>;
        using at96   = catenae::loudness_meter<sample, 2, 1920, 5>;
        const auto a = at441::from_spec(catenae::loudness_spec{44100.0});
        const auto b = at96::from_spec(catenae::loudness_spec{96000.0});
        ASSERT_TRUE(a.has_value());
        ASSERT_TRUE(b.has_value());
        for (const double level : {-23.0, -33.0}) {
            const auto ra = read(*a, 44100.0, {all_at<2>(20.0, level)});
            const auto rb = read(*b, 96000.0, {all_at<2>(20.0, level)});
            for (const readings& r : {ra, rb}) {
                EXPECT_NEAR(r.momentary, level, 0.1) << level;
                EXPECT_NEAR(r.short_term, level, 0.1) << level;
                EXPECT_NEAR(r.integrated, level, 0.1) << level;
            }
        }
    }

    // @relation(CAT-LOUDNESS-003, CAT-LOUDNESS-006, CAT-LOUDNESS-007, scope=function)
    TYPED_TEST(loudness, IntegratedIsTheHistogramsGatedMean) {
        using sample = TypeParam;
        using mono   = catenae::loudness_meter<sample, 1, 960, 5>;
        const auto m = mono::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(m.has_value());
        // 0 until the first block: the fourth step's end.
        auto st = rested<mono>();
        stream(*m, *st, 48000.0, {all_at<1>(0.4, -20.0)}, [&](std::size_t frame, const typename mono::result_type& p) {
            if (frame < 19200) {
                EXPECT_EQ(p.integrated, sample(0)) << frame;
            }
            else {
                EXPECT_GT(p.integrated, sample(0)) << frame;
            }
        });
        // Below the absolute gate nothing is counted.
        EXPECT_TRUE(std::isinf(read(*m, 48000.0, {all_at<1>(5.0, -75.0)}).integrated));
        // A programme of levels from -60 to -12 dBFS: the meter's integrated value is the card's
        // histogram over its own blocks (each step's momentary power, from the fourth), and within
        // 0.05 LU of BS.1770-4's exact gated mean over them.
        std::vector<piece<1>> programme;
        catenae_test::signal  levels(31);
        for (int i = 0; i < 40; ++i) {
            programme.push_back(all_at<1>(0.73, -60.0 + double(levels.next<std::uint32_t>() % 49)));
        }
        std::vector<double> blocks;
        sample              integrated = 0;
        st                             = rested<mono>();
        stream(*m, *st, 48000.0, programme, [&](std::size_t frame, const typename mono::result_type& p) {
            if (frame % 4800 == 0 && frame >= 19200) {
                blocks.push_back(lufs_of(p.momentary));
            }
            integrated = p.integrated;
        });
        const auto gated = [&](bool binned) {
            std::vector<double> l;
            for (const double b : blocks) {
                if (b > -70.0) {
                    l.push_back(binned ? -70.0 + 0.1 * std::fmin(999.0, std::round((b + 70.0) * 10.0)) : b);
                }
            }
            double sum = 0.0;
            for (const double x : l) {
                sum += std::pow(10.0, (x + 0.691) / 10.0);
            }
            const double gate  = 10.0 * std::log10(sum / double(l.size())) - 0.691 - 10.0;
            double       kept  = 0.0;
            double       total = 0.0;
            for (const double x : l) {
                if (x > gate) {
                    kept += 1.0;
                    total += std::pow(10.0, (x + 0.691) / 10.0);
                }
            }
            return 10.0 * std::log10(total / kept) - 0.691;
        };
        EXPECT_NEAR(lufs_of(integrated), gated(true), 0.002);
        EXPECT_NEAR(lufs_of(integrated), gated(false), 0.05);
        // Above the top bin, the top bin: +29.9 LUFS.
        const auto loud = mono::from_spec(catenae::loudness_spec{48000.0}, {sample(4000.0)});
        ASSERT_TRUE(loud.has_value());
        EXPECT_NEAR(read(*loud, 48000.0, {all_at<1>(1.0, 0.0)}).integrated, 29.9, 0.002);
        // The bins' constants.
        EXPECT_NEAR(std::pow(10.0, (-70.0 + 0.691) / 10.0), 1.1724653045822956e-07, 1e-20);
        EXPECT_NEAR(std::pow(10.0, 0.01), 1.023292992280754, 1e-15);
    }

    // @relation(CAT-LOUDNESS-004, CAT-LOUDNESS-009, scope=function)
    TYPED_TEST(loudness, MakeChecksTheStepAndWeights) {
        using sample = TypeParam;
        using stereo = catenae::loudness_meter<sample, 2, 960, 5>;
        EXPECT_TRUE(stereo::from_spec(catenae::loudness_spec{48000.0}).has_value());
        EXPECT_TRUE(stereo::from_spec(catenae::loudness_spec{47995.0}).has_value()); // 4799.5 rounds to 4800 frames
        EXPECT_EQ(stereo::from_spec(catenae::loudness_spec{44100.0}).error(), catenae::status::out_of_range);
        EXPECT_EQ(stereo::from_spec(catenae::loudness_spec{48010.0}).error(), catenae::status::out_of_range);
        EXPECT_EQ(stereo::from_spec(catenae::loudness_spec{0.0}).error(), catenae::status::invalid_argument);
        EXPECT_EQ(stereo::from_spec(catenae::loudness_spec{48000.0}, {sample(1), sample(-1)}).error(),
                  catenae::status::invalid_argument);
        EXPECT_EQ(
            stereo::from_spec(catenae::loudness_spec{48000.0}, {sample(1), std::numeric_limits<sample>::quiet_NaN()})
                .error(),
            catenae::status::invalid_argument);
        EXPECT_EQ(
            stereo::from_spec(catenae::loudness_spec{48000.0}, {sample(1), std::numeric_limits<sample>::infinity()})
                .error(),
            catenae::status::invalid_argument);
        EXPECT_TRUE(stereo::from_spec(catenae::loudness_spec{48000.0}, {sample(0), sample(0)}).has_value());
        // A table at run time with a weight it refuses reaches the handler.
        const auto design = catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(design.has_value());
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected,
                             static_cast<void>(stereo::from_table(*design, {sample(1), sample(-0.5)})));
        // A NaN or an infinity of either sign holds the filter's state until reset: the windows
        // read NaN, and no block of it is counted.
        const stereo meter = *stereo::from_spec(catenae::loudness_spec{48000.0});
        for (const sample bad : {std::numeric_limits<sample>::quiet_NaN(), std::numeric_limits<sample>::infinity(),
                                 -std::numeric_limits<sample>::infinity()}) {
            auto                st = rested<stereo>();
            std::vector<sample> in(2 * 960 * 40, sample(0.1));
            in[2 * 960 * 2] = bad;
            meter.analyze(*st, catenae::span<const sample>(in));
            EXPECT_TRUE(std::isnan(meter.result(*st).momentary)) << bad;
            EXPECT_TRUE(std::isnan(meter.result(*st).short_term)) << bad;
            EXPECT_EQ(meter.result(*st).integrated, sample(0)) << bad;
        }
    }

    // A bin's count stops at 2^32 - 1, 13 years of 100 ms steps: a block more leaves it there.
    // @relation(CAT-LOUDNESS-008, scope=function)
    TYPED_TEST(loudness, ABinStopsAtItsLargestCount) {
        using sample = TypeParam;
        using mono   = catenae::loudness_meter<sample, 1, 960, 5>;
        const auto m = mono::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(m.has_value());
        const auto ignore = [](std::size_t, const typename mono::result_type&) {};
        // From rest, a second at -20 dBFS: a block at each step's end from the fourth, 7 of them.
        auto st = rested<mono>();
        stream(*m, *st, 48000.0, {all_at<1>(1.0, -20.0)}, ignore);
        std::uint64_t counted = 0;
        for (const std::uint32_t n : st->blocks) {
            counted += n;
        }
        EXPECT_EQ(counted, 7u);
        // From rest with every bin at its largest count, the same second: every bin still there.
        constexpr std::uint32_t largest = std::numeric_limits<std::uint32_t>::max();
        st                              = rested<mono>();
        st->blocks.fill(largest);
        stream(*m, *st, 48000.0, {all_at<1>(1.0, -20.0)}, ignore);
        for (std::size_t b = 0; b < mono::bins; ++b) {
            EXPECT_EQ(st->blocks[b], largest) << "bin " << b;
        }
    }

    /// The sum of the last `count` entries of a ring whose oldest is at `slot`, oldest first, as
    /// the meter sums its hops.
    template <typename S, std::size_t N>
    S sum_of_last(const std::array<S, N>& ring, std::size_t slot, std::size_t count) {
        S sum = 0;
        for (std::size_t k = N - count; k < N; ++k) {
            sum += ring[(slot + k) % N];
        }
        return sum;
    }

    /// Whether any of the values is subnormal.
    template <typename S, std::size_t N>
    bool any_subnormal(const std::array<S, N>& values) {
        for (const S v : values) {
            const S a = std::fabs(v);
            if (a > S(0) && a < std::numeric_limits<S>::min()) {
                return true;
            }
        }
        return false;
    }

    // After a burst, silence: the meter's K-weighting decays as a biquad<S, 1, 2> stage's of the
    // same design does, its history the stage's bit for bit at every hop, under the build's
    // flush-to-zero setting and, where a bit governs S and no audit check reads it, under the
    // other. With the bits clear the history passes through subnormals within the hops run (40
    // hops of 960 frames in float, 180 in double), so a meter that flushed its own would differ.
    // Each hop's powers are those of the stage's output, summed as the meter sums them, bit for
    // bit; they reach 0 long before the history does, a square of the output.
    // @relation(CAT-LOUDNESS-010, scope=function)
    TYPED_TEST(loudness, SilenceDecaysAsABiquadStagesDoes) {
        using sample               = TypeParam;
        constexpr std::size_t hop  = 960;
        constexpr std::size_t hops = std::is_same<sample, float>::value ? 40 : 180;
        using mono                 = catenae::loudness_meter<sample, 1, hop, 5>;
        using stage                = catenae::biquad<sample, 1, 2>;
        const auto design          = catenae::k_weighting_design<sample>::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(design.has_value());
        const mono        meter = mono::from_table(*design, {sample(1)});
        stage             filter{*design};
        std::vector<bool> settings{CATENAE_FLUSH_TO_ZERO != 0};
        if constexpr (catenae::detail::k_subnormal_control<sample> && !catenae::detail::k_audit_level) {
            settings.push_back(CATENAE_FLUSH_TO_ZERO == 0);
        }
        for (const bool flushed : settings) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            typename stage::state                   fs{};
            catenae::no_workspace                   ws{};
            auto                                    st = rested<mono>();
            static_assert(sizeof(st->filter[0]) == sizeof(fs.z), "one channel's history, as the stage's");
            std::array<sample, 150> ring{}; // each hop's weighted sum, the oldest at `slot`
            std::size_t             slot      = 0;
            bool                    subnormal = false;
            std::vector<sample>     x(hop); // the burst, a full-scale square, then silence
            std::vector<sample>     y(hop);
            for (std::size_t f = 0; f < hop; ++f) {
                x[f] = f % 2 == 0 ? sample(1) : sample(-1);
            }
            for (std::size_t h = 0; h < hops; ++h) {
                if (h == 1) {
                    std::fill(x.begin(), x.end(), sample(0));
                }
                filter.run(fs, ws, catenae::span<const sample>(x), catenae::span<sample>(y));
                sample e = 0;
                for (const sample v : y) {
                    e += v * v;
                }
                sample q = 0;
                q += sample(1) * e;
                ring[slot]              = q;
                slot                    = slot + 1 == ring.size() ? 0 : slot + 1;
                const sample momentary  = sum_of_last(ring, slot, 20);  // the last 20 hops (400 ms)
                const sample short_term = sum_of_last(ring, slot, 150); // the last 150 (3 s)
                meter.analyze(*st, catenae::span<const sample>(x));
                EXPECT_EQ(std::memcmp(st->filter[0].data(), fs.z.data(), sizeof(fs.z)), 0)
                    << "hop " << h << ", flushed " << flushed;
                subnormal = subnormal || any_subnormal(fs.z);
                EXPECT_TRUE(
                    analyzer_test::same_bits(meter.result(*st).momentary, momentary / static_cast<sample>(hop * 20)))
                    << "hop " << h << ", flushed " << flushed;
                EXPECT_TRUE(
                    analyzer_test::same_bits(meter.result(*st).short_term, short_term / static_cast<sample>(hop * 150)))
                    << "hop " << h << ", flushed " << flushed;
            }
            if constexpr (catenae::detail::k_subnormal_control<sample>) {
                EXPECT_EQ(subnormal, !flushed);
            }
        }
    }

    // ---- The fixed-point profiles ----

    template <typename T>
    class loudness_fixed : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(loudness_fixed, fixed_formats, );

    /// A fixed design's rows in double, the last section's numerator times 2^k.
    template <typename D>
    std::array<catenae::detail::biquad_row<double>, 2> as_double(const D& d) {
        std::array<catenae::detail::biquad_row<double>, 2> rows{};
        for (std::size_t s = 0; s < 2; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                rows[s][j] = static_cast<double>(d.table()[s][j]) / 1073741824.0;
            }
        }
        for (std::size_t j = 0; j < 3; ++j) {
            rows[1][j] *= std::ldexp(1.0, d.gain_shift());
        }
        return rows;
    }

    // @relation(CAT-K-WEIGHTING-002, scope=function)
    TYPED_TEST(loudness_fixed, KWeightingTakesAGainShiftOf1) {
        // The shelf's b1 is -2.69 at 48 kHz, past Q2.30: scaled by the L-infinity rule it fits, and
        // the high-pass, which carries the shelf's +4 dB, fits with k = 1. Its response is the double
        // design's from 20 Hz to 20 kHz within, measured at 20 Hz, 0.0012 dB at 44.1 kHz, 0.0015 at
        // 48 and 0.0057 at 96 (float's own is 0.028 at 96, its card's).
        using format = TypeParam;
        using filter =
            std::conditional_t<std::is_same<format, catenae::q15>::value, catenae::q31, format>; // the meter's
        for (const auto& at : {std::array<double, 2>{44100.0, 0.0013}, std::array<double, 2>{48000.0, 0.0016},
                               std::array<double, 2>{96000.0, 0.006}}) {
            const double rate  = at[0];
            const auto   fixed = catenae::k_weighting_design<filter>::from_spec(catenae::loudness_spec{rate});
            const auto   exact = catenae::k_weighting_design<double>::from_spec(catenae::loudness_spec{rate});
            ASSERT_TRUE(fixed.has_value() && exact.has_value()) << rate;
            EXPECT_EQ(fixed->gain_shift(), 1) << rate;
            const auto rows = as_double(*fixed);
            double     dev  = 0.0;
            for (double hz = 20.0; hz <= 20000.0; hz *= 1.01) {
                dev = std::fmax(dev, std::fabs(20.0 * std::log10(std::abs(response(rows, hz, rate)))
                                               - 20.0 * std::log10(std::abs(response(exact->table(), hz, rate)))));
            }
            EXPECT_LT(dev, at[1]) << rate;
        }
        // In q15 the design's own minimum, 1e-3, refuses the high-pass's 38.1 Hz at 44.1 and 48 kHz;
        // the q15 meter filters as q31, so it is made there.
        if constexpr (std::is_same<format, catenae::q15>::value) {
            EXPECT_EQ(catenae::k_weighting_design<catenae::q15>::from_spec(catenae::loudness_spec{48000.0}).error(),
                      catenae::status::out_of_range);
            EXPECT_TRUE(
                catenae::k_weighting_design<catenae::q15>::from_spec(catenae::loudness_spec{32000.0}).has_value());
            EXPECT_TRUE(
                (catenae::loudness_meter<format, 2, 960, 5>::from_spec(catenae::loudness_spec{48000.0}).has_value()));
            static_assert(std::is_same<typename catenae::loudness_meter<format, 2, 960, 5>::design_type,
                                       catenae::biquad_design<catenae::q31, 2>>::value,
                          "the q15 meter's K-weighting is q31's");
        }
    }

    // Tech 3341's Table 1, tests 1 to 6, in fixed point.
    // @relation(CAT-LOUDNESS-005, scope=function)
    TYPED_TEST(loudness_fixed, Tech3341SteadyAndGatedTones) {
        using stereo = catenae::loudness_meter<TypeParam, 2, 960, 5>;
        const auto m = stereo::from_spec(catenae::loudness_spec{48000.0});
        ASSERT_TRUE(m.has_value());
        for (const double level : {-23.0, -33.0}) {
            auto     st = rested<stereo>();
            readings last{};
            stream(*m, *st, 48000.0, {all_at<2>(20.0, level)}, [&](std::size_t, const typename stereo::result_type& p) {
                last = {lufs_of(p.momentary), lufs_of(p.short_term), lufs_of(p.integrated)};
            });
            EXPECT_NEAR(last.momentary, level, 0.1) << level;
            EXPECT_NEAR(last.short_term, level, 0.1) << level;
            EXPECT_NEAR(last.integrated, level, 0.002) << level;
        }
        EXPECT_NEAR(read(*m, 48000.0, {all_at<2>(10, -36), all_at<2>(60, -23), all_at<2>(10, -36)}).integrated, -23.0,
                    0.1);
        EXPECT_NEAR(
            read(*m, 48000.0,
                 {all_at<2>(10, -72), all_at<2>(10, -36), all_at<2>(60, -23), all_at<2>(10, -36), all_at<2>(10, -72)})
                .integrated,
            -23.0, 0.1);
        EXPECT_NEAR(read(*m, 48000.0, {all_at<2>(20, -26), all_at<2>(20.1, -20), all_at<2>(20, -26)}).integrated, -23.0,
                    0.1);
        using five        = catenae::loudness_meter<TypeParam, 5, 960, 5>;
        const auto five_m = five::from_spec(catenae::loudness_spec{48000.0}, {1.0f, 1.0f, 1.0f, 1.41f, 1.41f});
        ASSERT_TRUE(five_m.has_value());
        EXPECT_NEAR(read(*five_m, 48000.0, {piece<5>{20.0, {-28, -28, -24, -30, -30}}}).integrated, -23.0, 0.1);
    }

    // @relation(CAT-LOUDNESS-005, scope=function)
    TYPED_TEST(loudness_fixed, PowersFollowTheFloatMeters) {
        // Each hop's momentary power against the float meter's, fed the same samples (the fixed
        // format's integers over its full scale), in LU: the fixed meter's own arithmetic, its
        // squares of a Q2.29 value rounded and summed in 64 bits.
        using format    = TypeParam;
        using raw       = catenae::storage_t<format>;
        using fixed_m   = catenae::loudness_meter<format, 1, 960, 5>;
        using float_m   = catenae::loudness_meter<float, 1, 960, 5>;
        const auto   fm = fixed_m::from_spec(catenae::loudness_spec{48000.0});
        const auto   gm = float_m::from_spec(catenae::loudness_spec{48000.0});
        const double fs = std::ldexp(1.0, catenae::format_traits<format>::fraction_bits);
        ASSERT_TRUE(fm.has_value() && gm.has_value());
        const std::vector<double> period = cycle_of(1000.0, 48000.0);
        for (const double level : {-6.0, -23.0, -60.0}) {
            std::vector<raw>   xr(period.size());
            std::vector<float> xf(period.size());
            for (std::size_t i = 0; i < period.size(); ++i) {
                xr[i] = static_cast<raw>(std::round(std::pow(10.0, level / 20.0) * period[i] * fs));
                xf[i] = static_cast<float>(static_cast<double>(xr[i]) / fs);
            }
            auto   sa    = rested<fixed_m>();
            auto   sb    = rested<float_m>();
            double worst = 0.0;
            for (std::size_t hop = 0; hop < 100; ++hop) { // 2 s of 20 ms hops
                for (std::size_t f = 0; f < 960; f += period.size()) {
                    fm->analyze(*sa, catenae::span<const raw>(xr));
                    gm->analyze(*sb, catenae::span<const float>(xf));
                }
                if (hop >= 20) { // from the fifth step, the window full
                    worst = std::fmax(
                        worst, std::fabs(lufs_of(fm->result(*sa).momentary) - lufs_of(gm->result(*sb).momentary)));
                }
            }
            EXPECT_LT(worst, 1e-3) << level;
        }
    }

    // @relation(CAT-K-WEIGHTING-002, scope=function)
    TEST(k_weighting, ExampleQ31TableIsWhatMakeGives) {
        const auto& table = example::k_weighting_48k_q31;
        const auto  made  = *catenae::k_weighting_design<catenae::q31>::from_spec(catenae::loudness_spec{48000.0});
        for (std::size_t s = 0; s < 2; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                EXPECT_LE(std::abs(static_cast<long long>(table.table()[s][j]) - made.table()[s][j]), 1) << s << j;
            }
        }
        EXPECT_EQ(table.gain_shift(), 1);
        EXPECT_EQ(table.gain_shift(), made.gain_shift());
        EXPECT_EQ(table.tail_frames(), made.tail_frames());
    }

} // namespace
