/// @file test_ppm.cpp
/// @brief The peak programme meter's contract and its design's (include/catenae/ppm_meter.h,
/// ppm_design.h).
//
// Copyright 2026 Timothy Place

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "analyzer_support.h"
#include "catenae/check.h"
#include "catenae/ppm_design.h"
#include "catenae/ppm_meter.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/harness.h"
#include "meters.h"

namespace {

    template <typename T>
    class ppm : public ::testing::Test {};

    using floating = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(ppm, floating, );

    /// One channel's readings, frame by frame, over `frames` frames that `signal(i)` gives: `at(i,
    /// y)` sees each. Nothing is stored, so a run of seconds fits a Cortex-M's memory.
    template <typename T, typename Signal, typename At>
    void stream(const catenae::ppm_design<T>& design, std::size_t frames, Signal signal, At at) {
        using meter_t = catenae::ppm_meter<T, 1, 1>;
        const meter_t           meter{design};
        typename meter_t::state st{};
        for (std::size_t i = 0; i < frames; ++i) {
            const T x = signal(i);
            meter.analyze(st, catenae::span<const T>(&x, 1));
            at(i, meter.result(st)[0]);
        }
    }

    /// A burst of 5 kHz at full scale from phase 0, `ms` long, then silence.
    template <typename T>
    auto burst(double rate, double ms) {
        const auto n = static_cast<std::size_t>(std::lround(ms * rate / 1000.0));
        return [rate, n](std::size_t i) {
            return i < n ? static_cast<T>(std::sin(6.283185307179586 * 5000.0 * double(i) / rate)) : T{0};
        };
    }

    /// The tolerance of a reading that follows from a design's rounding to T.
    template <typename T>
    constexpr double rounding_db() {
        return std::is_same<T, float>::value ? 0.2 : 1e-6;
    }

    /// The largest reading over `ms` of a signal, in dB.
    template <typename T, typename Signal>
    double largest_db(const catenae::ppm_design<T>& design, double rate, double ms, Signal signal) {
        double top = 0.0;
        stream(design, static_cast<std::size_t>(std::lround(ms * rate / 1000.0)), signal,
               [&top](std::size_t, T y) { top = static_cast<double>(y) > top ? static_cast<double>(y) : top; });
        return 20.0 * std::log10(top);
    }

    // @relation(CAT-PPM-DESIGN-001, scope=function)
    TYPED_TEST(ppm, EbuDesignReadsItsIntegrationAndReturn) {
        using sample = TypeParam;
        for (const double rate : {44100.0, 48000.0, 96000.0}) {
            const auto design = catenae::ppm_design<sample>::from_spec(catenae::ebu_ppm(rate));
            ASSERT_TRUE(design.has_value()) << rate;
            // The 10 ms burst reads 2 dB below the steady reading (the steady: 0.5 s of tone).
            const double steady = largest_db(*design, rate, 500.0, burst<sample>(rate, 500.0));
            const double ten    = largest_db(*design, rate, 60.0, burst<sample>(rate, 10.0));
            EXPECT_NEAR(ten - steady, -2.0, 0.01) << rate;
            // The release falls 24 dB in 2.8 s, within rounding to T.
            const double fall =
                2800.0 * rate / 1000.0 * 20.0 * std::log10(static_cast<double>(design->numbers().release));
            EXPECT_NEAR(fall, -24.0, rounding_db<sample>()) << rate;
        }
        const catenae::ppm_spec ebu = catenae::ebu_ppm(48000.0);
        EXPECT_EQ(ebu.integration_ms, 10.0);
        EXPECT_EQ(ebu.return_db, 24.0);
        EXPECT_EQ(ebu.return_ms, 2800.0);
    }

    // @relation(CAT-PPM-002, CAT-PPM-004, CAT-PPM-005, scope=function)
    TYPED_TEST(ppm, EbuBurstTableAsMeasured) {
        using sample        = TypeParam;
        const double rate   = 48000.0;
        const auto   design = *catenae::ppm_design<sample>::from_spec(catenae::ebu_ppm(rate));
        const double steady = largest_db(design, rate, 500.0, burst<sample>(rate, 500.0));

        // EBU Tech 3205-E Table 2, in dB below the steady reading, beside what this detector
        // reads: the first three within the table's tolerance, the last two below it (the card's
        // honest limit).
        struct row {
            double ms, table, tolerance, reads;
        };

        const std::array<row, 5> rows{{{100.0, 0.0, 0.5, -0.01},
                                       {10.0, -2.0, 0.5, -2.00},
                                       {5.0, -4.0, 0.75, -4.37},
                                       {1.5, -9.0, 1.0, -11.13},
                                       {0.5, -17.0, 2.0, -19.31}}};
        for (const row& r : rows) {
            const double reads = largest_db(design, rate, r.ms + 50.0, burst<sample>(rate, r.ms)) - steady;
            EXPECT_NEAR(reads, r.reads, 0.05) << r.ms << " ms";
            EXPECT_EQ(std::fabs(reads - r.table) <= r.tolerance, r.ms >= 5.0) << r.ms << " ms";
        }
        // A steady 1 kHz sine reads 0.21 dB below its peak: the detector's ripple between peaks.
        const double sine_1k =
            largest_db(design, rate, 500.0,
                       [rate](std::size_t i) {
                           return static_cast<sample>(0.5 * std::sin(6.283185307179586 * 1000.0 * double(i) / rate));
                       })
            - 20.0 * std::log10(0.5);
        EXPECT_NEAR(sine_1k, -0.21, 0.01);
        // A steady tone removed: the reading falls 24 dB in 2.8 s, at a constant rate.
        double at_stop = 0.0;
        double later   = 0.0;
        stream(design, 24000 + 134400, burst<sample>(rate, 500.0), [&](std::size_t i, sample y) {
            if (i == 24000 - 1) {
                at_stop = 20.0 * std::log10(static_cast<double>(y));
            }
            if (i == 24000 - 1 + 134400) {
                later = 20.0 * std::log10(static_cast<double>(y));
            }
        });
        EXPECT_NEAR(later - at_stop, -24.0, rounding_db<sample>());
    }

    // @relation(CAT-PPM-001, scope=function)
    TYPED_TEST(ppm, EachFrameFollowsTheDetector) {
        using sample                  = TypeParam;
        constexpr std::size_t ch      = 2;
        constexpr std::size_t hop     = 64;
        const auto            design  = *catenae::ppm_design<sample>::from_spec(catenae::ebu_ppm(48000.0));
        const sample          attack  = design.numbers().attack;
        const sample          release = design.numbers().release;
        std::vector<sample>   in      = analyzer_test::noise<sample>(ch * (hop * 20 + 9), 31);
        for (std::size_t i = 0; i < in.size(); ++i) {
            in[i] *= static_cast<sample>(i % 3000 < 1500 ? 1.0 : 0.01); // loud, then quiet: both branches
        }
        std::vector<std::array<sample, ch>> expected;
        std::array<sample, ch>              y{};
        for (std::size_t f = 0; f * ch < in.size(); ++f) {
            for (std::size_t c = 0; c < ch; ++c) {
                const sample a = std::fabs(in[f * ch + c]);
                if (a > y[c]) {
                    y[c] += attack * (a - y[c]);
                }
                else {
                    y[c] *= release;
                }
                y[c] = y[c] < std::numeric_limits<sample>::min() ? sample{0} : y[c];
            }
            if ((f + 1) % hop == 0) {
                expected.push_back(y);
            }
        }
        const catenae::ppm_meter<sample, ch, hop> meter{design};
        for (const std::size_t largest : {std::size_t{1}, std::size_t{19}, hop}) {
            EXPECT_TRUE(analyzer_test::same_results(analyzer_test::results_of(meter, in, largest, 7), expected))
                << "calls up to " << largest;
        }
    }

    // @relation(CAT-PPM-002, CAT-PPM-006, scope=function)
    TYPED_TEST(ppm, SilenceHoldsNoSubnormalAndANonFiniteSampleHolds) {
        using sample      = TypeParam;
        const auto design = *catenae::ppm_design<sample>::from_spec(catenae::ebu_ppm(48000.0));
        // A tiny level, its attack and then its release, reaches exactly 0, never a subnormal.
        bool reached_zero = false;
        bool subnormal    = false;
        stream(
            design, 200000,
            [](std::size_t i) { return i == 0 ? std::numeric_limits<sample>::min() * sample{1000} : sample{0}; },
            [&](std::size_t, sample y) {
                const bool zero = !(y > sample{0});
                subnormal       = subnormal || (!zero && y < std::numeric_limits<sample>::min());
                reached_zero    = reached_zero || zero;
            });
        EXPECT_FALSE(subnormal);
        EXPECT_TRUE(reached_zero);
        // A NaN holds its channel until reset.
        std::vector<sample> poisoned(64, sample{0.5});
        poisoned[3]  = std::numeric_limits<sample>::quiet_NaN();
        const auto p = analyzer_test::results_of(catenae::ppm_meter<sample, 1, 8>{design}, poisoned, 8, 1);
        ASSERT_EQ(p.size(), 8u);
        for (const auto& r : p) {
            EXPECT_TRUE(std::isnan(r[0]));
        }
        // An infinity of either sign holds it at plus infinity.
        for (const sample bad : {std::numeric_limits<sample>::infinity(), -std::numeric_limits<sample>::infinity()}) {
            std::vector<sample> held(64, sample{0.5});
            held[3]      = bad;
            const auto h = analyzer_test::results_of(catenae::ppm_meter<sample, 1, 8>{design}, held, 8, 1);
            ASSERT_EQ(h.size(), 8u);
            for (const auto& r : h) {
                EXPECT_TRUE(std::isinf(r[0]) && r[0] > sample{0}) << bad;
            }
        }
        EXPECT_TRUE(std::isinf(catenae::ppm_meter<sample, 1, 8>::dbfs(sample{0})));
        EXPECT_NEAR(static_cast<double>(catenae::ppm_meter<sample, 1, 8>::dbfs(sample{0.5})), -6.0206, 1e-4);
    }

    // @relation(CAT-PPM-DESIGN-002, scope=function)
    TYPED_TEST(ppm, MakeRejectsWhatItsCardNames) {
        using d          = catenae::ppm_design<TypeParam>;
        const double nan = std::numeric_limits<double>::quiet_NaN();
        const double inf = std::numeric_limits<double>::infinity();
        for (const catenae::ppm_spec bad :
             {catenae::ppm_spec{nan, 10.0, 24.0, 2800.0}, catenae::ppm_spec{48000.0, inf, 24.0, 2800.0},
              catenae::ppm_spec{48000.0, 10.0, 0.0, 2800.0}, catenae::ppm_spec{48000.0, 10.0, 24.0, -1.0},
              catenae::ppm_spec{0.0, 10.0, 24.0, 2800.0}}) {
            const auto r = d::from_spec(bad);
            ASSERT_FALSE(r.has_value());
            EXPECT_EQ(r.error(), catenae::status::invalid_argument);
        }
        // A rate not above 10 kHz; an integration above 1 s; a burst of one frame, at phase 0 a
        // single zero; and a tone so near Nyquist that 10 ms of it holds no sample near its peak.
        for (const catenae::ppm_spec far :
             {catenae::ppm_spec{10000.0, 10.0, 24.0, 2800.0}, catenae::ppm_spec{48000.0, 1001.0, 24.0, 2800.0},
              catenae::ppm_spec{48000.0, 1000.0 / 48000.0, 24.0, 2800.0},
              catenae::ppm_spec{10001.0, 10.0, 24.0, 2800.0}}) {
            const auto r = d::from_spec(far);
            ASSERT_FALSE(r.has_value());
            EXPECT_EQ(r.error(), catenae::status::out_of_range);
        }
        // Accepted: 1 s, five frames of burst at 48 kHz, and 22.05 kHz.
        EXPECT_TRUE(d::from_spec({48000.0, 1000.0, 24.0, 2800.0}).has_value());
        EXPECT_TRUE(d::from_spec({48000.0, 5000.0 / 48000.0, 24.0, 2800.0}).has_value());
        EXPECT_TRUE(d::from_spec({22050.0, 10.0, 24.0, 2800.0}).has_value());
    }

    // @relation(CAT-PPM-DESIGN-001, scope=function)
    TEST(ppm_design, ExampleTableIsTheEbuDesign) {
        // examples/meters.h holds from_spec(ebu_ppm(48000.0))'s numbers as printed on the hosted Linux
        // leg; another libm may round the double design to the next float.
        const auto made  = *catenae::ppm_design<float>::from_spec(catenae::ebu_ppm(48000.0));
        const auto table = example::ebu_ppm_48k.numbers();
        const auto ulp   = [](float x) { return std::nextafter(x, 2.0f) - x; };
        EXPECT_LE(std::fabs(made.numbers().attack - table.attack), ulp(table.attack));
        EXPECT_LE(std::fabs(made.numbers().release - table.release), ulp(table.release));
    }

    // @relation(CAT-PPM-DESIGN-003, scope=function)
    TYPED_TEST(ppm, FromTableChecksItsNumbers) {
        using d          = catenae::ppm_design<TypeParam>;
        const auto made  = *d::from_spec(catenae::ebu_ppm(48000.0));
        const auto again = d::from_table(made.numbers());
        EXPECT_EQ(again.numbers().attack, made.numbers().attack);
        EXPECT_EQ(again.numbers().release, made.numbers().release);
        auto n    = made.numbers();
        n.release = TypeParam{1};
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(n)));
        n.release = TypeParam{0.5};
        n.attack  = TypeParam{0};
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(n)));
        n.attack = std::numeric_limits<TypeParam>::quiet_NaN();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(n)));
        constexpr auto table = d::from_table({TypeParam{0.25}, TypeParam{0.5}});
        static_assert(table.numbers().attack >= TypeParam{0.25} && table.numbers().attack <= TypeParam{0.25},
                      "a constant design from a table");
    }

    // ---- The fixed-point profiles ----

    template <typename T>
    class ppm_fixed : public ::testing::Test {};

    using fixed_formats = ::testing::Types<catenae::q15, catenae::q31, catenae::q4_27>;
    TYPED_TEST_SUITE(ppm_fixed, fixed_formats, );

    /// A value of full scale v in format S, rounded and saturated.
    template <typename S>
    catenae::storage_t<S> in_format(double v) {
        using raw        = catenae::storage_t<S>;
        const double fs  = std::ldexp(1.0, catenae::format_traits<S>::fraction_bits);
        const double r   = std::round(v * fs);
        const double top = static_cast<double>(std::numeric_limits<raw>::max());
        const double low = static_cast<double>(std::numeric_limits<raw>::min());
        return static_cast<raw>(r > top ? top : (r < low ? low : r));
    }

    /// The fixed meter's readings over `frames` of `signal(i)` (full-scale doubles), in dB.
    template <typename S, typename Signal, typename At>
    void stream_fixed(const catenae::ppm_design<S>& design, std::size_t frames, Signal signal, At at) {
        using meter_t = catenae::ppm_meter<S, 1, 1>;
        using raw     = catenae::storage_t<S>;
        const meter_t           meter{design};
        typename meter_t::state st{};
        for (std::size_t i = 0; i < frames; ++i) {
            const raw x = in_format<S>(signal(i));
            meter.analyze(st, catenae::span<const raw>(&x, 1));
            at(i, meter.result(st)[0]);
        }
    }

    template <typename S, typename Signal>
    double largest_fixed_db(const catenae::ppm_design<S>& design, double rate, double ms, Signal signal) {
        using level_t = typename catenae::ppm_meter<S, 1, 1>::level_type;
        level_t top   = 0;
        stream_fixed(design, static_cast<std::size_t>(std::lround(ms * rate / 1000.0)), signal,
                     [&top](std::size_t, level_t y) { top = y > top ? y : top; });
        return static_cast<double>(catenae::ppm_meter<S, 1, 1>::dbfs(top));
    }

    /// A burst of 5 kHz at full scale from phase 0, `ms` long, then silence, as doubles.
    auto burst_of(double rate, double ms, double level = 1.0) {
        const auto n = static_cast<std::size_t>(std::lround(ms * rate / 1000.0));
        return [rate, n, level](std::size_t i) {
            return i < n ? level * std::sin(6.283185307179586 * 5000.0 * double(i) / rate) : 0.0;
        };
    }

    /// The card's fixed-point detector, written again: |x| saturated, widened to Q0.31 for q15,
    /// then the rise or the release, each a floor of a value that is not negative.
    template <typename S>
    std::int64_t detector_step(std::int64_t y, catenae::storage_t<S> x, std::int64_t attack, std::int64_t release) {
        using raw      = catenae::storage_t<S>;
        std::int64_t a = x;
        a              = a < 0 ? -a : a;
        a              = a > std::numeric_limits<raw>::max() ? std::numeric_limits<raw>::max() : a;
        a              = std::is_same<S, catenae::q15>::value ? a * 65536 : a;
        return a > y ? y + attack * (a - y) / 2147483648 : y * release / 2147483648;
    }

    // @relation(CAT-PPM-003, scope=function)
    TYPED_TEST(ppm_fixed, EachFrameFollowsTheFixedDetector) {
        using format                       = TypeParam;
        using raw                          = catenae::storage_t<format>;
        using meter_t                      = catenae::ppm_meter<format, 2, 7>;
        const auto                  design = *catenae::ppm_design<format>::from_spec(catenae::ebu_ppm(48000.0));
        const meter_t               meter{design};
        typename meter_t::state     st{};
        catenae_test::signal        noise(21);
        const std::int64_t          attack  = design.numbers().attack;
        const std::int64_t          release = design.numbers().release;
        std::array<std::int64_t, 2> y{};
        for (std::size_t per_call = 1; per_call < 60; ++per_call) {
            std::vector<raw> x(2 * per_call);
            for (raw& v : x) {
                v = noise.next<raw>();
                v = per_call % 5 == 0 ? static_cast<raw>(0) : v; // stretches of silence, so it releases
            }
            meter.analyze(st, catenae::span<const raw>(x));
            for (std::size_t i = 0; i < x.size(); ++i) {
                y[i % 2] = detector_step<format>(y[i % 2], x[i], attack, release);
            }
            EXPECT_EQ(st.level[0], y[0]) << per_call;
            EXPECT_EQ(st.level[1], y[1]) << per_call;
        }
    }

    // @relation(CAT-PPM-003, CAT-PPM-004, CAT-PPM-005, CAT-PPM-008, scope=function)
    TYPED_TEST(ppm_fixed, EbuBurstTableReadsAsFloatDoes) {
        // The float detector's numbers (CAT-PPM-002), within 0.05 dB in every fixed format.
        using format        = TypeParam;
        const double rate   = 48000.0;
        const auto   design = *catenae::ppm_design<format>::from_spec(catenae::ebu_ppm(rate));
        const double steady = largest_fixed_db(design, rate, 500.0, burst_of(rate, 500.0, 0.999));
        const std::array<std::array<double, 2>, 5> rows{
            {{100.0, -0.01}, {10.0, -2.00}, {5.0, -4.37}, {1.5, -11.13}, {0.5, -19.31}}};
        for (const auto& r : rows) {
            const double reads = largest_fixed_db(design, rate, r[0] + 50.0, burst_of(rate, r[0], 0.999)) - steady;
            EXPECT_NEAR(reads, r[1], 0.05) << r[0] << " ms";
        }
        const double sine_1k =
            largest_fixed_db(
                design, rate, 500.0,
                [rate](std::size_t i) { return 0.5 * std::sin(6.283185307179586 * 1000.0 * double(i) / rate); })
            - 20.0 * std::log10(0.5);
        EXPECT_NEAR(sine_1k, -0.21, 0.01);
        // The fall: 24 dB in 2.8 s, each frame's floor taking up to an LSB more, so it reads a little
        // fast, by the level's integers: measured 0.0014 dB in q15 and q31, whose levels are Q0.31,
        // and 0.024 in Q4.27, whose levels are 16 times smaller integers.
        using level_t   = typename catenae::ppm_meter<format, 1, 1>::level_type;
        level_t at_stop = 0;
        level_t later   = 0;
        stream_fixed(design, 24000 + 134400, burst_of(rate, 500.0, 0.999), [&](std::size_t i, level_t y) {
            at_stop = i == 24000 - 1 ? y : at_stop;
            later   = i == 24000 - 1 + 134400 ? y : later;
        });
        using meter_t      = catenae::ppm_meter<format, 1, 1>;
        const double fall  = static_cast<double>(meter_t::dbfs(later) - meter_t::dbfs(at_stop));
        const double slack = std::is_same<format, catenae::q4_27>::value ? 0.03 : 0.002;
        EXPECT_LT(fall, -24.0);
        EXPECT_GT(fall, -24.0 - slack);
        // The requirement's figures, to their last digit.
        if (std::is_same<format, catenae::q4_27>::value) {
            EXPECT_NEAR(-24.0 - fall, 0.024, 0.0005);
        }
        else {
            EXPECT_NEAR(-24.0 - fall, 0.0014, 0.00005);
        }
    }

    // @relation(CAT-PPM-003, CAT-PPM-007, scope=function)
    TYPED_TEST(ppm_fixed, BelowItsStepTheLevelFallsAnLsbAFrame) {
        // At 48 kHz the release takes less than one LSB a frame below 1 / (1 - release) = 48,641
        // LSB of the level (-92.9 dBFS in q15 and q31, whose levels are Q0.31; -68.8 in Q4.27,
        // whose level is its own): from there y falls exactly one LSB a frame, so it is 0 after
        // as many frames as it held LSB.
        using format        = TypeParam;
        using meter_t       = catenae::ppm_meter<format, 1, 1>;
        using raw           = catenae::storage_t<format>;
        const auto   design = *catenae::ppm_design<format>::from_spec(catenae::ebu_ppm(48000.0));
        const double step   = 2147483648.0 / (2147483648.0 - static_cast<double>(design.numbers().release));
        EXPECT_NEAR(step, 48641.0, 1.0);
        const meter_t           meter{design};
        typename meter_t::state st{};
        st.level[0]    = 40000;
        const raw zero = 0;
        for (std::size_t i = 0; i < 40000; ++i) {
            EXPECT_EQ(st.level[0], static_cast<std::int32_t>(40000 - i)) << i;
            if (st.level[0] != static_cast<std::int32_t>(40000 - i)) {
                break;
            }
            meter.analyze(st, catenae::span<const raw>(&zero, 1));
        }
        EXPECT_EQ(st.level[0], 0);
        const double below = static_cast<double>(meter_t::dbfs(48641));
        const double want  = std::is_same<format, catenae::q4_27>::value ? -68.8 : -92.9;
        EXPECT_NEAR(below, want, 0.05);
    }

    // @relation(CAT-PPM-DESIGN-004, scope=function)
    TYPED_TEST(ppm_fixed, MakeRoundsItsNumbersToQ0_31) {
        using d = catenae::ppm_design<TypeParam>;
        for (const double rate : {44100.0, 48000.0, 96000.0}) {
            const auto exact = catenae::detail::ppm_numbers_of(catenae::ebu_ppm(rate));
            const auto made  = d::from_spec(catenae::ebu_ppm(rate));
            ASSERT_TRUE(exact.has_value() && made.has_value()) << rate;
            EXPECT_EQ(static_cast<long long>(made->numbers().attack), std::llround(exact->attack * 2147483648.0));
            EXPECT_EQ(static_cast<long long>(made->numbers().release), std::llround(exact->release * 2147483648.0));
        }
        EXPECT_EQ(catenae::detail::ppm_coefficient<std::int32_t>(1.0), 2147483647); // 1 held at the largest
        const auto again = d::from_table(d::from_spec(catenae::ebu_ppm(48000.0))->numbers());
        EXPECT_GT(again.numbers().attack, 0);
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table({0, 1000})));
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table({1000, 0})));
    }

    // @relation(CAT-PPM-DESIGN-004, scope=function)
    TEST(ppm_design, ExampleQ31TableIsWhatMakeGives) {
        const auto made = *catenae::ppm_design<catenae::q31>::from_spec(catenae::ebu_ppm(48000.0));
        EXPECT_LE(std::abs(static_cast<long long>(example::ebu_ppm_48k_q31.numbers().attack) - made.numbers().attack),
                  1);
        EXPECT_LE(std::abs(static_cast<long long>(example::ebu_ppm_48k_q31.numbers().release) - made.numbers().release),
                  1);
    }

} // namespace
