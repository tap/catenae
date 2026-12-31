/// @file test_fir_negative_latency.cpp
/// @brief A minimum-phase bell that boosts, as an FIR, whose group delay at DC is below 0: the latency fir_any and
/// fft_fir_any state, and what a chain, a rate changer, steady, parallel, each_band, planar_section and
/// oversample make of it (include/catenae/fir_design.h, fft_fir_design.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/delay.h"
#include "catenae/each_band.h"
#include "catenae/fft_fir.h"
#include "catenae/fir.h"
#include "catenae/gain.h"
#include "catenae/oversample.h"
#include "catenae/parallel.h"
#include "catenae/planar_section.h"
#include "catenae/resample.h"
#include "catenae/steady.h"

namespace {

    constexpr std::size_t k_taps = 255; ///< the bell's response is below 2e-9 of its first value by here
    constexpr std::size_t k_hop  = 256;

    using catenae::align;
    using catenae::stage_latency;

    template <typename S>
    using taps_t = std::array<S, k_taps>;

    template <typename S>
    using direct = catenae::fir_any<S, 1, k_taps>;

    template <typename S>
    using fast = catenae::fft_fir_any<S, 1, k_taps, k_hop>;

    /// The cookbook's bell at 1/24 of a cycle per sample and Q 1, whose poles and zeros are inside the
    /// unit circle, so it is of minimum phase.
    template <typename S>
    catenae::biquad_design<S> bell(double gain_db) {
        const auto made = catenae::biquad_design<S>::from_spec(
            catenae::biquad_spec{catenae::biquad_response::peaking, 1.0 / 24.0, 1.0, gain_db});
        EXPECT_TRUE(made.has_value());
        return *made;
    }

    /// Its impulse response, cut at the taps: the recursion in double, each tap rounded once.
    template <typename S>
    taps_t<S> response(double gain_db) {
        const auto c = bell<double>(gain_db).table()[0];
        taps_t<S>  h{};
        double     before = 0.0;
        double     last   = 0.0;
        for (std::size_t n = 0; n < k_taps; ++n) {
            const double y = (n < 3 ? c[n] : 0.0) - c[3] * last - c[4] * before;
            before         = last;
            last           = y;
            h[n]           = static_cast<S>(y);
        }
        return h;
    }

    /// The taps' sum: their gain at DC.
    template <typename S>
    double dc_gain(const taps_t<S>& h) {
        double sum = 0.0;
        for (const S v : h) {
            sum += static_cast<double>(v);
        }
        return sum;
    }

    /// The group delay at DC, sum n h / sum h.
    template <typename S>
    double dc_delay(const taps_t<S>& h) {
        double moment = 0.0;
        for (std::size_t n = 0; n < k_taps; ++n) {
            moment += static_cast<double>(n) * static_cast<double>(h[n]);
        }
        return moment / dc_gain(h);
    }

    /// The latency a generator measures from the taps: the group delay at DC, and how far it departs
    /// from that at 65 frequencies to Nyquist, where the response is within 3 dB of its peak.
    template <typename S>
    stage_latency measured(const taps_t<S>& h) {
        constexpr double       k_pi = 3.14159265358979323846;
        std::array<double, 65> magnitude{};
        std::array<double, 65> delay{};
        for (std::size_t i = 0; i < magnitude.size(); ++i) {
            const std::complex<double> step = std::polar(1.0, -k_pi * static_cast<double>(i) / 64.0);
            std::complex<double>       at   = 1.0;
            std::complex<double>       sum  = 0.0;
            std::complex<double>       ramp = 0.0;
            for (std::size_t n = 0; n < k_taps; ++n) {
                const double tap = static_cast<double>(h[n]);
                sum += tap * at;
                ramp += static_cast<double>(n) * tap * at;
                at *= step;
            }
            magnitude[i] = std::abs(sum);
            delay[i]     = std::real(ramp / sum);
        }
        const double floor   = *std::max_element(magnitude.begin(), magnitude.end()) / std::sqrt(2.0);
        const double nominal = dc_delay(h);
        double       widest  = 0.0;
        for (std::size_t i = 0; i < magnitude.size(); ++i) {
            if (magnitude[i] >= floor) {
                widest = std::max(widest, std::fabs(delay[i] - nominal));
            }
        }
        return {static_cast<float>(nominal), static_cast<float>(widest)};
    }

    /// A bell's taps in a table that outlives the designs that view it, their design, the latency it
    /// states, and the storage of their spectrum.
    template <typename S>
    struct boost {
        using direct_design = typename direct<S>::design_type;
        using fast_design   = typename fast<S>::design_type;

        taps_t<S>                                   taps;
        stage_latency                               stated;
        direct_design                               design;
        std::vector<typename fast_design::bin_type> bins;
        std::vector<catenae::complex<double>>       work;

        explicit boost(double gain_db)
        : taps(response<S>(gain_db))
        , stated(measured(taps))
        , design(direct_design::from_table(catenae::table_view<S, k_taps>(taps), stated))
        , bins(fast_design::bins)
        , work(fast_design::workspace_size) {}

        boost(const boost&)            = delete;
        boost& operator=(const boost&) = delete;

        /// The same taps' spectrum, by from_taps().
        fast_design spectrum() {
            const auto made = fast_design::from_taps(
                design,
                catenae::span<typename fast_design::bin_type, fast_design::bins>(bins.data(), fast_design::bins),
                catenae::span<catenae::complex<double>, fast_design::workspace_size>(work.data(),
                                                                                     fast_design::workspace_size));
            EXPECT_TRUE(made.has_value());
            return *made;
        }
    };

    /// How late a ramp comes out of a mono 1:1 chain, by its last frame, its gain at DC `gain`: once the
    /// taps are full, a filter's output of n is gain (n - d), d its group delay at DC.
    template <typename Chain>
    double ramp_delay(const Chain& c, double gain) {
        using value                    = typename Chain::input_port::value_type;
        constexpr std::size_t k_frames = 4 * k_hop;
        const auto            mem      = std::make_unique<catenae::memory_of<Chain>>();
        c.reset(mem->state);
        std::vector<value> in(k_frames);
        for (std::size_t n = 0; n < k_frames; ++n) {
            in[n] = static_cast<value>(static_cast<double>(n) / static_cast<double>(k_frames));
        }
        std::vector<value> out(k_frames);
        std::size_t        written = 0;
        for (std::size_t at = 0; at < k_frames; at += 64) {
            written += c.process(mem->state, mem->workspace, catenae::span<const value>(in.data() + at, 64),
                                 catenae::span<value>(out.data() + written, k_frames - written));
        }
        EXPECT_EQ(written, k_frames);
        const double last = static_cast<double>(out[k_frames - 1]) * static_cast<double>(k_frames) / gain;
        return static_cast<double>(k_frames - 1) - last;
    }

    template <typename S>
    class fir_negative_latency : public ::testing::Test {
      protected:
        /// How far a ramp's delay may stand from the taps': the format's rounding of a value near 1, in
        /// frames of a ramp that rises by 1 in 1024 of them.
        static constexpr double k_ramp = std::is_same<S, float>::value ? 2e-3 : 1e-9;
    };

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(fir_negative_latency, formats, );

    // The design states what sum n h / sum h is, below 0, which is the group delay of the filter the
    // taps were cut from, and the stage says the same; a slow signal comes out that far ahead.
    // @relation(CAT-FIR-DESIGN-004, CAT-FIR-002, scope=function)
    TYPED_TEST(fir_negative_latency, ABoostsFirStatesItsGroupDelayAtDc) {
        using v = TypeParam;
        const boost<v> b(9.0);
        const double   delay = dc_delay(b.taps);
        EXPECT_LT(delay, -4.0);
        EXPECT_NEAR(delay, static_cast<double>(bell<double>(9.0).latency().nominal), 1e-4);
        const direct<v> stage(b.design);
        EXPECT_FLOAT_EQ(b.design.latency().nominal, static_cast<float>(delay));
        EXPECT_FLOAT_EQ(stage.latency().nominal, static_cast<float>(delay));
        EXPECT_FLOAT_EQ(stage.latency().deviation, b.stated.deviation);
        EXPECT_GT(stage.latency().deviation, 0.0f);
        EXPECT_NEAR(ramp_delay(catenae::chain(stage), dc_gain(b.taps)), delay, this->k_ramp);
    }

    // from_taps() carries it, and from_table() takes it.
    // @relation(CAT-FFT-FIR-DESIGN-001, CAT-FFT-FIR-DESIGN-002, CAT-FFT-FIR-002, scope=function)
    TYPED_TEST(fir_negative_latency, ItsSpectrumStatesTheSame) {
        using v = TypeParam;
        boost<v>     b(9.0);
        const double delay = dc_delay(b.taps);
        const auto   made  = b.spectrum();
        EXPECT_FLOAT_EQ(made.latency().nominal, static_cast<float>(delay));
        EXPECT_FLOAT_EQ(made.latency().deviation, b.stated.deviation);
        using design_type = typename fast<v>::design_type;
        using bin_type    = typename design_type::bin_type;
        const catenae::span<bin_type, design_type::bins>       written(b.bins.data(), design_type::bins);
        const catenae::table_view<bin_type, design_type::bins> table(written);
        const design_type                                      again = design_type::from_table(table, b.stated);
        EXPECT_FLOAT_EQ(again.latency().nominal, static_cast<float>(delay));
        const fast<v> stage(made);
        EXPECT_FLOAT_EQ(stage.latency().nominal, static_cast<float>(delay));
        EXPECT_NEAR(ramp_delay(catenae::chain(stage), dc_gain(b.taps)), delay, this->k_ramp);
    }

    // Summed with its sign, and carried by a rate's factor both ways.
    // @relation(CAT-CHAIN-008, CAT-CHAIN-023, scope=function)
    TYPED_TEST(fir_negative_latency, AChainAddsItWithItsSign) {
        using v       = TypeParam;
        using doubled = catenae::up2<v, 1>;
        using halved  = catenae::down2<v, 1>;
        using level   = catenae::gain<v, 1>;
        const boost<v>  b(9.0);
        const direct<v> stage(b.design);
        const float     delay = b.stated.nominal;
        const auto      late  = catenae::delay<v, 1, 10>{} | stage;
        EXPECT_FLOAT_EQ(late.latency().nominal, 10.0f + delay);
        EXPECT_FLOAT_EQ(late.latency().deviation, b.stated.deviation);
        EXPECT_NEAR(ramp_delay(late, dc_gain(b.taps)), 10.0 + dc_delay(b.taps), this->k_ramp);
        const auto two = stage | stage;
        EXPECT_FLOAT_EQ(two.latency().nominal, 2.0f * delay);

        const auto  up   = stage | doubled{} | level{v{1}, 0};
        const float held = catenae::stage<1>(up).latency().nominal;
        EXPECT_FLOAT_EQ(up.latency().nominal, 2.0f * delay + held);
        EXPECT_FLOAT_EQ(up.latency().deviation, 2.0f * b.stated.deviation);
        EXPECT_FLOAT_EQ(up.template latency_before<doubled>().nominal, delay);
        EXPECT_FLOAT_EQ(up.template latency_before<level>().nominal, 2.0f * delay + held);
        const auto down = stage | halved{};
        EXPECT_FLOAT_EQ(down.latency().nominal, 0.5f * delay + catenae::stage<1>(down).latency().nominal);
        EXPECT_FLOAT_EQ(down.template latency_before<halved>().nominal, delay);
    }

    // The priming added to it: nothing around the direct form, a hop less a frame around the fast one.
    // @relation(CAT-STEADY-003, scope=function)
    TYPED_TEST(fir_negative_latency, SteadyAddsItsPriming) {
        using v = TypeParam;
        boost<v>                         b(9.0);
        const float                      delay = b.stated.nominal;
        const catenae::steady<direct<v>> even{direct<v>(b.design)};
        const catenae::steady<fast<v>>   hops{fast<v>(b.spectrum())};
        EXPECT_FLOAT_EQ(even.latency().nominal, delay);
        EXPECT_LT(even.latency().nominal, 0.0f);
        EXPECT_FLOAT_EQ(hops.latency().nominal, 255.0f + delay);
        EXPECT_FLOAT_EQ(hops.latency().deviation, b.stated.deviation);
        EXPECT_NEAR(ramp_delay(catenae::chain(even), dc_gain(b.taps)), dc_delay(b.taps), this->k_ramp);
        EXPECT_NEAR(ramp_delay(catenae::chain(hops), dc_gain(b.taps)), 255.0 + dc_delay(b.taps), this->k_ramp);
    }

    // The latest arm's nominal, the arm of none being later than the boost, and the larger of two below
    // 0; the deviation reaches the earliest.
    // @relation(CAT-PARALLEL-003, CAT-EACH-BAND-005, scope=function)
    TYPED_TEST(fir_negative_latency, ByTheCallerTheLatestArmIsStated) {
        using v = TypeParam;
        const boost<v>            b(9.0);
        const boost<v>            less(3.0);
        const direct<v>           stage(b.design);
        const direct<v>           other(less.design);
        const catenae::gain<v, 1> dry{v{1}, 0};
        const float               delay = b.stated.nominal;
        const float               near  = less.stated.nominal;
        ASSERT_LT(near, 0.0f);
        ASSERT_LT(delay, near);
        const float widest = std::max(b.stated.deviation, less.stated.deviation);

        const catenae::parallel<direct<v>, catenae::gain<v, 1>, align::by_caller> wet_and_dry{stage, dry};
        EXPECT_FLOAT_EQ(wet_and_dry.latency().nominal, 0.0f);
        EXPECT_FLOAT_EQ(wet_and_dry.latency().deviation, b.stated.deviation - delay);
        const catenae::parallel<catenae::gain<v, 1>, direct<v>, align::by_caller> dry_and_wet{dry, stage};
        EXPECT_FLOAT_EQ(dry_and_wet.latency().nominal, 0.0f);
        EXPECT_FLOAT_EQ(dry_and_wet.latency().deviation, b.stated.deviation - delay);
        const catenae::parallel<direct<v>, direct<v>, align::by_caller> both{stage, other};
        EXPECT_FLOAT_EQ(both.latency().nominal, near);
        EXPECT_FLOAT_EQ(both.latency().deviation, widest + (near - delay));

        const catenae::each_band_by_caller bands{stage, other};
        EXPECT_FLOAT_EQ(bands.latency().nominal, near);
        EXPECT_FLOAT_EQ(bands.latency().deviation, widest + (near - delay));
        const catenae::each_band_by_caller three{stage, other, dry};
        EXPECT_FLOAT_EQ(three.latency().nominal, 0.0f);
        EXPECT_FLOAT_EQ(three.latency().deviation, widest - delay);
    }

    // The mono chain's own over each channel, and half of it, with the half-bands' 19 frames, inside an
    // oversampler of 2.
    // @relation(CAT-PLANAR-002, CAT-CHAIN-008, scope=function)
    TYPED_TEST(fir_negative_latency, TheOtherHoldersCarryIt) {
        using v = TypeParam;
        const boost<v>                              b(9.0);
        const direct<v>                             stage(b.design);
        const catenae::planar_section<2, direct<v>> each{catenae::chain(stage)};
        EXPECT_FLOAT_EQ(each.latency().nominal, b.stated.nominal);
        EXPECT_FLOAT_EQ(each.latency().deviation, b.stated.deviation);
        const catenae::oversample<2, direct<v>> inside{stage};
        EXPECT_FLOAT_EQ(inside.latency().nominal, 19.0f + 0.5f * b.stated.nominal);
        EXPECT_FLOAT_EQ(inside.latency().deviation, 0.5f * b.stated.deviation);
    }

} // namespace
