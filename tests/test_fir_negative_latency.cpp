/// @file test_fir_negative_latency.cpp
/// @brief A minimum-phase bell that boosts, as an FIR, whose group delay at DC is below 0: the latency fir_any and
/// fft_fir_any state, in float, double and q31, and what a chain, a rate changer, steady, parallel, each_band,
/// planar_section and oversample make of it; and what a table's latency may state and what its taps and its
/// spectrum's imaginary parts are read as, under either flush-to-zero setting of the thread
/// (include/catenae/fir_design.h, fft_fir_design.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad_design.h"
#include "catenae/chain.h"
#include "catenae/compiler.h"
#include "catenae/delay.h"
#include "catenae/detail/float_bits.h"
#include "catenae/each_band.h"
#include "catenae/fft_fir.h"
#include "catenae/fir.h"
#include "catenae/gain.h"
#include "catenae/oversample.h"
#include "catenae/parallel.h"
#include "catenae/planar_section.h"
#include "catenae/resample.h"
#include "catenae/sample_format.h"
#include "catenae/steady.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/floating_point.h"

namespace {

    constexpr std::size_t k_taps = 255; ///< the bell's response is below 2e-9 of its first value by here
    constexpr std::size_t k_hop  = 256;

    using catenae::align;
    using catenae::stage_latency;

    /// One tap of a format's design: its own value in float and double, a Q1.30 integer in q31.
    template <typename S>
    using tap_t = typename catenae::fir_design<S, k_taps, catenae::fir_phase::any>::coefficient_type;

    /// The taps, by the type of one.
    template <typename T>
    using taps_t = std::array<T, k_taps>;

    /// What a tap of 1 is: 1, or Q1.30's 2^30.
    template <typename T>
    constexpr double k_tap_one = std::is_floating_point<T>::value ? 1.0 : 1073741824.0;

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
    template <typename T>
    taps_t<T> response(double gain_db) {
        const auto c = bell<double>(gain_db).table()[0];
        taps_t<T>  h{};
        double     before = 0.0;
        double     last   = 0.0;
        for (std::size_t n = 0; n < k_taps; ++n) {
            const double y = (n < 3 ? c[n] : 0.0) - c[3] * last - c[4] * before;
            before         = last;
            last           = y;
            if constexpr (std::is_floating_point<T>::value) {
                h[n] = static_cast<T>(y);
            }
            else {
                h[n] = static_cast<T>(std::llround(y * k_tap_one<T>));
            }
        }
        return h;
    }

    /// The taps' sum: their gain at DC.
    template <typename T>
    double dc_gain(const taps_t<T>& h) {
        double sum = 0.0;
        for (const T v : h) {
            sum += static_cast<double>(v);
        }
        return sum / k_tap_one<T>;
    }

    /// The group delay at DC, sum n h / sum h.
    template <typename T>
    double dc_delay(const taps_t<T>& h) {
        double moment = 0.0;
        for (std::size_t n = 0; n < k_taps; ++n) {
            moment += static_cast<double>(n) * static_cast<double>(h[n]);
        }
        return moment / (dc_gain(h) * k_tap_one<T>);
    }

    /// The latency a generator measures from the taps: the group delay at DC, and how far it departs
    /// from that at 65 frequencies to Nyquist, where the response is within 3 dB of its peak.
    template <typename T>
    stage_latency measured(const taps_t<T>& h) {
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

        taps_t<tap_t<S>>                            taps;
        stage_latency                               stated;
        direct_design                               design;
        std::vector<typename fast_design::bin_type> bins;
        std::vector<catenae::complex<double>>       work;

        explicit boost(double gain_db)
        : taps(response<tap_t<S>>(gain_db))
        , stated(measured(taps))
        , design(direct_design::from_table(catenae::table_view<tap_t<S>, k_taps>(taps), stated))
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

    /// How late a ramp to `peak` comes out of a mono 1:1 chain, by its last frame, its gain at DC `gain`:
    /// once the taps are full, a filter's output of n is gain (n - d), d its group delay at DC. In fixed
    /// point each frame of the ramp is an integer exactly.
    template <typename Chain>
    double ramp_delay(const Chain& c, double gain, double peak = 1.0) {
        using format                   = typename Chain::input_port::format;
        using value                    = typename Chain::input_port::value_type;
        constexpr std::size_t k_frames = 4 * k_hop;
        const double          scale    = peak * std::ldexp(1.0, catenae::format_traits<format>::fraction_bits);
        const auto            mem      = std::make_unique<catenae::memory_of<Chain>>();
        c.reset(mem->state);
        std::vector<value> in(k_frames);
        for (std::size_t n = 0; n < k_frames; ++n) {
            in[n] = static_cast<value>(static_cast<double>(n) / static_cast<double>(k_frames) * scale);
        }
        std::vector<value> out(k_frames);
        std::size_t        written = 0;
        for (std::size_t at = 0; at < k_frames; at += 64) {
            written += c.process(mem->state, mem->workspace, catenae::span<const value>(in.data() + at, 64),
                                 catenae::span<value>(out.data() + written, k_frames - written));
        }
        EXPECT_EQ(written, k_frames);
        const double last = static_cast<double>(out[k_frames - 1]) / scale * static_cast<double>(k_frames) / gain;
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

    // In q31, whose taps are Q1.30 and whose spectrum is Q2.29: the table's design and the spectrum's
    // state the delay of the taps as rounded, below 0, and a ramp to half of full scale comes out
    // ahead by it through both stages.
    // @relation(CAT-FIR-DESIGN-004, CAT-FFT-FIR-DESIGN-001, CAT-FFT-FIR-DESIGN-002, scope=function)
    TEST(fir_negative_latency_fixed, Q31StatesAndShowsTheSame) {
        using v           = catenae::q31;
        using design_type = fast<v>::design_type;
        using bin_type    = design_type::bin_type;
        boost<v>     b(9.0);
        const double delay = dc_delay(b.taps);
        const double gain  = dc_gain(b.taps);
        EXPECT_LT(delay, -4.0);
        EXPECT_NEAR(delay, static_cast<double>(bell<double>(9.0).latency().nominal), 1e-4);
        const direct<v> stage(b.design);
        EXPECT_FLOAT_EQ(stage.latency().nominal, static_cast<float>(delay));
        EXPECT_FLOAT_EQ(stage.latency().deviation, b.stated.deviation);
        const auto made = b.spectrum();
        EXPECT_FLOAT_EQ(made.latency().nominal, static_cast<float>(delay));
        EXPECT_FLOAT_EQ(made.latency().deviation, b.stated.deviation);
        const catenae::span<bin_type, design_type::bins>       written(b.bins.data(), design_type::bins);
        const catenae::table_view<bin_type, design_type::bins> table(written);
        EXPECT_FLOAT_EQ(design_type::from_table(table, b.stated).latency().nominal, static_cast<float>(delay));
        const fast<v> hops(made);
        EXPECT_FLOAT_EQ(hops.latency().nominal, static_cast<float>(delay));

        // The ramp rises by 2^20 a frame, so the direct form's one rounding is 1e-6 of a frame. The fast
        // form's floor is its transforms': x86-64 measures 3.3e-5 of a frame on the own engine, and the
        // bound a back end's floor is held to at this hop, -136 dBFS rms, is 3.2e-4.
        const double slow = ramp_delay(catenae::chain(stage), gain, 0.5) - delay;
        const double fft  = ramp_delay(catenae::chain(hops), gain, 0.5) - delay;
        std::printf("[ floor ] q31 ramp against its taps' delay: direct %.3g frames, fft_fir %.3g\n", slow, fft);
        EXPECT_NEAR(slow, 0.0, 1e-5);
        EXPECT_NEAR(fft, 0.0, 1e-2);
    }

    /// The float of these bits, made with no arithmetic and from a value the compiler cannot have read,
    /// so that what compares it does so when the test runs, in the thread's mode.
    float of_bits(std::uint32_t bits) noexcept {
        volatile std::uint32_t held = bits;
        const std::uint32_t    read = held;
        float                  x    = 0.0f;
        std::memcpy(&x, &read, sizeof x);
        return x;
    }

    /// A float's bits, read back through a volatile, so that what compares them compares integers: a
    /// thread that flushes to zero reads a subnormal float as zero.
    std::uint32_t bits_of(float x) noexcept {
        std::uint32_t bits = 0;
        std::memcpy(&bits, &x, sizeof bits);
        volatile std::uint32_t held = bits;
        return held;
    }

    constexpr std::uint32_t k_zero       = 0x00000000U;
    constexpr std::uint32_t k_below      = 0x80000000U; ///< the sign: alone, -0
    constexpr std::uint32_t k_least      = 0x00000001U; ///< float's smallest positive value, a subnormal
    constexpr std::uint32_t k_subnormal  = 0x007FFFFFU; ///< the largest subnormal
    constexpr std::uint32_t k_normal     = 0x00800000U; ///< the smallest normal value
    constexpr std::uint32_t k_half       = 0x3F000000U; ///< 0.5
    constexpr std::uint32_t k_most       = 0x7F7FFFFFU; ///< the largest finite value
    constexpr std::uint32_t k_infinite   = 0x7F800000U;
    constexpr std::uint32_t k_not_number = 0x7FC00000U;

    /// What from_table made of a latency: whether it refused the table, and the bits its design states.
    struct table_outcome {
        bool          refused;
        std::uint32_t nominal;
        std::uint32_t deviation;
    };

    /// A valid table of three taps, and one of a spectrum's three bins at a hop of 2.
    constexpr std::array<float, 3>                   k_three      = {0.5f, 0.375f, 0.125f};
    constexpr std::array<catenae::complex<float>, 3> k_three_bins = {{{0.5f, 0.0f}, {0.25f, -0.25f}, {0.0f, 0.0f}}};

    /// What the direct design of that table states, given this latency.
    stage_latency direct_states(stage_latency stated) noexcept {
        return catenae::fir_any_design<float, 3>::from_table(k_three, stated).latency();
    }

    /// What the spectrum's design states, given it.
    stage_latency spectrum_states(stage_latency stated) noexcept {
        return catenae::fft_fir_any_design<float, 3, 2>::from_table(k_three_bins, stated).latency();
    }

    /// One of the two from_table overloads given a latency by its bits, loaded when the test runs.
    table_outcome table_of(stage_latency (*states)(stage_latency), std::uint32_t nominal, std::uint32_t deviation) {
        table_outcome outcome   = {true, 0U, 0U};
        auto          statement = [&]() {
            const stage_latency made = states(stage_latency{of_bits(nominal), of_bits(deviation)});
            outcome                  = {false, bits_of(made.nominal), bits_of(made.deviation)};
        };
        if (catenae_test::fails_a_check(&catenae_test::invoke<decltype(statement)>, &statement)) {
            EXPECT_EQ(static_cast<int>(catenae_test::trap().code), static_cast<int>(catenae::check::table_rejected));
        }
        return outcome;
    }

    constexpr float k_tiny = std::numeric_limits<float>::denorm_min();

    // In a constant the comparison is IEEE's: -0 is accepted, and a subnormal above 0 is a deviation.
    constexpr auto k_zero_below = catenae::fir_any_design<float, 3>::from_table(k_three, {-0.25f, -0.0f});
    constexpr auto k_tiny_above = catenae::fir_any_design<float, 3>::from_table(k_three, {-0.25f, k_tiny});
    static_assert(!(k_tiny_above.latency().deviation < k_tiny) && !(k_tiny_above.latency().deviation > k_tiny),
                  "a subnormal deviation above 0 is stated as given");

    // What is no latency is refused, and what is one is stated, with the thread's flush-to-zero bits set
    // and clear: a NaN and an infinity are neither under either, and a deviation that is not subnormal
    // is read as it is. Each value is loaded from its bits when the test runs.
    // @relation(CAT-FIR-DESIGN-004, CAT-FFT-FIR-DESIGN-002, scope=function)
    TEST(fir_table_latency, IsCheckedAlikeWhateverTheFlushToZero) {
        const std::uint32_t ahead = bits_of(-0.25f);
        EXPECT_EQ(bits_of(k_zero_below.latency().deviation), 0U) << "a constant's -0 is stated as 0";
        EXPECT_EQ(bits_of(k_tiny_above.latency().deviation), k_least);
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            for (const auto states : {&direct_states, &spectrum_states}) {
                // A nominal latency of either sign, as given, to float's ends and through its subnormals.
                for (const std::uint32_t nominal :
                     {ahead, k_zero, k_below, k_least, k_below | k_least, k_subnormal, k_below | k_subnormal, k_normal,
                      k_below | k_normal, k_most, k_below | k_most}) {
                    const table_outcome made = table_of(states, nominal, k_half);
                    EXPECT_FALSE(made.refused) << flushed << " " << nominal;
                    EXPECT_EQ(made.nominal, nominal) << flushed;
                    EXPECT_EQ(made.deviation, k_half) << flushed << " " << nominal;
                }
                // A deviation above 0 as given; 0 of either sign as 0.
                for (const std::uint32_t deviation : {k_normal, k_half, k_most}) {
                    const table_outcome made = table_of(states, ahead, deviation);
                    EXPECT_FALSE(made.refused) << flushed << " " << deviation;
                    EXPECT_EQ(made.nominal, ahead) << flushed << " " << deviation;
                    EXPECT_EQ(made.deviation, deviation) << flushed;
                }
                for (const std::uint32_t zero : {k_zero, k_below}) {
                    const table_outcome made = table_of(states, ahead, zero);
                    EXPECT_FALSE(made.refused) << flushed << " " << zero;
                    EXPECT_EQ(made.deviation, 0U) << flushed << " " << zero;
                }
                // A nominal latency that is not finite or not a number.
                for (const std::uint32_t nominal :
                     {k_infinite, k_below | k_infinite, k_not_number, k_below | k_not_number}) {
                    EXPECT_TRUE(table_of(states, nominal, k_half).refused) << flushed << " " << nominal;
                    EXPECT_TRUE(table_of(states, nominal, 0U).refused) << flushed << " " << nominal;
                }
                // Such a deviation, and one below 0 that is not subnormal.
                for (const std::uint32_t deviation :
                     {k_infinite, k_below | k_infinite, k_not_number, k_below | k_not_number, k_below | k_normal,
                      k_below | k_half, k_below | k_most}) {
                    EXPECT_TRUE(table_of(states, ahead, deviation).refused) << flushed << " " << deviation;
                    EXPECT_TRUE(table_of(states, k_half, deviation).refused) << flushed << " " << deviation;
                }
            }
        }
    }

    // A subnormal deviation is read by its bits, whatever the thread that makes the design reads of it: one
    // below 0 is refused and one above 0 is stated as given, with the thread's flush-to-zero bits set and clear.
    // @relation(CAT-FIR-DESIGN-006, CAT-FFT-FIR-DESIGN-005, scope=function)
    TEST(fir_table_latency, ASubnormalDeviationIsReadByItsBits) {
        const std::uint32_t ahead = bits_of(-0.25f);
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            // Where a control bit governs float both settings are run; elsewhere neither flushes.
            EXPECT_EQ(catenae::detail::subnormals_flushed<float>(),
                      flushed && catenae::detail::k_subnormal_control<float>);
            for (const auto states : {&direct_states, &spectrum_states}) {
                for (const std::uint32_t nominal : {ahead, k_half}) {
                    for (const std::uint32_t subnormal : {k_least, k_subnormal}) {
                        const table_outcome above = table_of(states, nominal, subnormal);
                        EXPECT_FALSE(above.refused) << flushed << " " << subnormal;
                        EXPECT_EQ(above.nominal, nominal) << flushed << " " << subnormal;
                        EXPECT_EQ(above.deviation, subnormal) << flushed;
                        EXPECT_TRUE(table_of(states, nominal, k_below | subnormal).refused)
                            << flushed << " " << subnormal;
                    }
                }
            }
        }
    }

    /// A format's values by their bits: float's in 32, double's in 64.
    template <typename F>
    struct bits_in;

    template <>
    struct bits_in<float> {
        using type = std::uint32_t;

        static constexpr type below     = 0x80000000U; ///< the sign: alone, -0
        static constexpr type least     = 0x00000001U; ///< the smallest positive value, a subnormal
        static constexpr type subnormal = 0x007FFFFFU; ///< the largest subnormal
        static constexpr type half      = 0x3F000000U; ///< 0.5
        static constexpr type quarter   = 0x3E800000U; ///< 0.25
    };

    template <>
    struct bits_in<double> {
        using type = std::uint64_t;

        static constexpr type below     = 0x8000000000000000U;
        static constexpr type least     = 0x0000000000000001U;
        static constexpr type subnormal = 0x000FFFFFFFFFFFFFU;
        static constexpr type half      = 0x3FE0000000000000U;
        static constexpr type quarter   = 0x3FD0000000000000U;
    };

    /// The value of these bits, made with no arithmetic and from bits the compiler cannot have read.
    template <typename F>
    F value_of(typename bits_in<F>::type bits) noexcept {
        volatile typename bits_in<F>::type held = bits;
        const typename bits_in<F>::type    read = held;
        F                                  x    = 0;
        std::memcpy(&x, &read, sizeof x);
        return x;
    }

    /// Whether the linear-phase design of five taps refuses these, each given by its bits.
    template <typename F>
    bool taps_refused(const std::array<typename bits_in<F>::type, 5>& bits) {
        bool refused   = true;
        auto statement = [&]() {
            std::array<F, 5> taps{};
            for (std::size_t n = 0; n < taps.size(); ++n) {
                taps[n] = value_of<F>(bits[n]);
            }
            static_cast<void>(catenae::fir_design<F, 5>::from_table(taps));
            refused = false;
        };
        if (catenae_test::fails_a_check(&catenae_test::invoke<decltype(statement)>, &statement)) {
            EXPECT_EQ(static_cast<int>(catenae_test::trap().code), static_cast<int>(catenae::check::table_rejected));
        }
        return refused;
    }

    /// Whether the linear-phase spectrum of three bins at a hop of 2 is refused, its DC and Nyquist bins'
    /// imaginary parts given by their bits; the bin between them has a subnormal in each part.
    template <typename F>
    bool spectrum_refused(typename bits_in<F>::type dc, typename bits_in<F>::type nyquist) {
        bool refused   = true;
        auto statement = [&]() {
            const F                                  tiny = value_of<F>(bits_in<F>::least);
            const std::array<catenae::complex<F>, 3> bins = {
                {{F(0.5), value_of<F>(dc)}, {tiny, -tiny}, {F(0.25), value_of<F>(nyquist)}}};
            const catenae::table_view<catenae::complex<F>, 3> view(bins);
            static_cast<void>(catenae::fft_fir_design<F, 3, 2>::from_table(view));
            refused = false;
        };
        if (catenae_test::fails_a_check(&catenae_test::invoke<decltype(statement)>, &statement)) {
            EXPECT_EQ(static_cast<int>(catenae_test::trap().code), static_cast<int>(catenae::check::table_rejected));
        }
        return refused;
    }

    // What the checks read of a value (include/catenae/detail/float_bits.h), in a constant: its sign, whether
    // it is zero, finite or subnormal, and whether two are one value or each other's opposite.
    template <typename F>
    constexpr bool bits_read_in_a_constant() noexcept {
        using limits      = std::numeric_limits<F>;
        constexpr F tiny  = limits::denorm_min();
        constexpr F small = limits::min();
        namespace d       = catenae::detail;
        return !d::float_sign(F(0)) && d::float_sign(-F(0)) && d::float_sign(-tiny) && !d::float_sign(tiny)
               && d::float_is_zero(F(0)) && d::float_is_zero(-F(0)) && !d::float_is_zero(tiny)
               && !d::float_is_zero(-tiny) && d::float_is_finite(tiny) && d::float_is_finite(limits::max())
               && !d::float_is_finite(limits::infinity()) && !d::float_is_finite(-limits::infinity())
               && !d::float_is_finite(limits::quiet_NaN()) && d::float_is_subnormal(tiny)
               && d::float_is_subnormal(-tiny) && !d::float_is_subnormal(F(0)) && !d::float_is_subnormal(-F(0))
               && !d::float_is_subnormal(small) && !d::float_is_subnormal(limits::infinity())
               && d::float_is_finite_not_below_zero(F(0)) && d::float_is_finite_not_below_zero(-F(0))
               && d::float_is_finite_not_below_zero(tiny) && !d::float_is_finite_not_below_zero(-tiny)
               && d::float_is_finite_not_below_zero(limits::max()) && !d::float_is_finite_not_below_zero(-small)
               && !d::float_is_finite_not_below_zero(limits::infinity())
               && !d::float_is_finite_not_below_zero(limits::quiet_NaN()) && d::float_same(F(0), -F(0))
               && d::float_same(tiny, tiny) && !d::float_same(tiny, F(0)) && !d::float_same(tiny, -tiny)
               && !d::float_same(tiny, F(2) * tiny) && d::float_same(F(0.5), F(0.5)) && !d::float_same(F(0.5), -F(0.5))
               && d::float_opposite(F(0), F(0)) && d::float_opposite(tiny, -tiny) && !d::float_opposite(tiny, tiny)
               && !d::float_opposite(tiny, F(0)) && d::float_opposite(F(0.5), -F(0.5));
    }

    static_assert(bits_read_in_a_constant<float>(), "a float's bits, read in a constant");
    static_assert(bits_read_in_a_constant<double>(), "a double's bits, read in a constant");

    template <typename F>
    class fir_table_bits : public ::testing::Test {};

    using floats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(fir_table_bits, floats, );

    // In a constant a subnormal tap is a tap: two of the same bits are symmetric, and one with its sign
    // turned antisymmetric.
    constexpr auto k_tiny_ends  = catenae::fir_design<float, 5>::from_table({k_tiny, 0.5f, 0.25f, 0.5f, k_tiny});
    constexpr auto k_tiny_turns = catenae::fir_design<float, 5>::from_table({k_tiny, 0.5f, 0.0f, -0.5f, -k_tiny});
    static_assert(k_tiny_ends.table()[0] > 0.0f && k_tiny_turns.table()[4] < 0.0f, "the subnormal taps are kept");

    // Taps are compared by their bits, with the thread's flush-to-zero bits set and clear: a subnormal tap is
    // not zero and not another subnormal, so taps symmetric or antisymmetric but for one are refused, where a
    // thread that flushes would read each as zero; and +0 and -0 are one value.
    // @relation(CAT-FIR-DESIGN-004, CAT-FIR-DESIGN-006, scope=function)
    TYPED_TEST(fir_table_bits, TapsAreSymmetricByTheirBits) {
        using b = bits_in<TypeParam>;
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            SCOPED_TRACE(flushed);
            // Symmetric: zeros of either sign, and subnormals of the same bits.
            EXPECT_FALSE(taps_refused<TypeParam>({0U, b::half, b::quarter, b::half, 0U}));
            EXPECT_FALSE(taps_refused<TypeParam>({0U, b::half, b::quarter, b::half, b::below}));
            EXPECT_FALSE(taps_refused<TypeParam>({b::least, b::half, b::quarter, b::half, b::least}));
            EXPECT_FALSE(taps_refused<TypeParam>(
                {b::below | b::subnormal, b::half, b::least, b::half, b::below | b::subnormal}));
            // Symmetric but for a subnormal: against zero, against another, against itself below 0.
            EXPECT_TRUE(taps_refused<TypeParam>({b::least, b::half, b::quarter, b::half, 0U}));
            EXPECT_TRUE(taps_refused<TypeParam>({0U, b::half, b::quarter, b::half, b::below | b::least}));
            EXPECT_TRUE(taps_refused<TypeParam>({b::least, b::half, b::quarter, b::half, b::subnormal}));
            EXPECT_TRUE(taps_refused<TypeParam>({b::least, b::half, b::quarter, b::half, b::below | b::least}));
            // Antisymmetric: zeros of either sign, and a subnormal against itself with its sign turned.
            EXPECT_FALSE(taps_refused<TypeParam>({0U, b::half, 0U, b::below | b::half, b::below}));
            EXPECT_FALSE(
                taps_refused<TypeParam>({b::least, b::half, b::below, b::below | b::half, b::below | b::least}));
            // Antisymmetric but for a subnormal: at an end, and the middle tap, which is its own opposite
            // only where it is zero.
            EXPECT_TRUE(taps_refused<TypeParam>({b::least, b::half, 0U, b::below | b::half, 0U}));
            EXPECT_TRUE(taps_refused<TypeParam>({b::subnormal, b::half, 0U, b::below | b::half, b::below | b::least}));
            EXPECT_TRUE(taps_refused<TypeParam>({0U, b::half, b::least, b::below | b::half, 0U}));
            EXPECT_TRUE(taps_refused<TypeParam>({0U, b::half, b::below | b::least, b::below | b::half, 0U}));
        }
    }

    // The same at run time, each value loaded from its bits, with the thread's flush-to-zero bits set and
    // clear: a thread that flushes reads a subnormal as zero, and the bits do not.
    // @relation(CAT-FIR-DESIGN-006, scope=function)
    TYPED_TEST(fir_table_bits, AValuesBitsAreReadWhateverTheFlushToZero) {
        using b             = bits_in<TypeParam>;
        namespace d         = catenae::detail;
        const auto infinite = b::below - (b::below >> (std::is_same<TypeParam, float>::value ? 8 : 11));
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            SCOPED_TRACE(flushed);
            const TypeParam zero  = value_of<TypeParam>(0U);
            const TypeParam minus = value_of<TypeParam>(b::below);
            const TypeParam tiny  = value_of<TypeParam>(b::least);
            const TypeParam under = value_of<TypeParam>(b::below | b::subnormal);
            const TypeParam half  = value_of<TypeParam>(b::half);
            const TypeParam most  = value_of<TypeParam>(infinite - 1U);
            const TypeParam past  = value_of<TypeParam>(infinite);
            const TypeParam none  = value_of<TypeParam>(infinite | b::quarter);
            EXPECT_TRUE(!d::float_sign(zero) && d::float_sign(minus) && !d::float_sign(tiny) && d::float_sign(under));
            EXPECT_TRUE(d::float_is_zero(zero) && d::float_is_zero(minus));
            EXPECT_FALSE(d::float_is_zero(tiny) || d::float_is_zero(under) || d::float_is_zero(half));
            EXPECT_TRUE(d::float_is_finite(tiny) && d::float_is_finite(under) && d::float_is_finite(most));
            EXPECT_FALSE(d::float_is_finite(past) || d::float_is_finite(none));
            EXPECT_TRUE(d::float_is_subnormal(tiny) && d::float_is_subnormal(under));
            EXPECT_FALSE(d::float_is_subnormal(zero) || d::float_is_subnormal(minus) || d::float_is_subnormal(half)
                         || d::float_is_subnormal(past) || d::float_is_subnormal(none));
            EXPECT_TRUE(d::float_is_finite_not_below_zero(zero) && d::float_is_finite_not_below_zero(minus)
                        && d::float_is_finite_not_below_zero(tiny) && d::float_is_finite_not_below_zero(most));
            EXPECT_FALSE(d::float_is_finite_not_below_zero(under) || d::float_is_finite_not_below_zero(past)
                         || d::float_is_finite_not_below_zero(none));
            EXPECT_TRUE(d::float_same(zero, minus) && d::float_same(tiny, tiny) && d::float_same(half, half));
            EXPECT_FALSE(d::float_same(tiny, zero) || d::float_same(under, minus) || d::float_same(tiny, under));
            EXPECT_TRUE(d::float_opposite(zero, zero) && d::float_opposite(zero, minus));
            EXPECT_TRUE(d::float_opposite(tiny, value_of<TypeParam>(b::below | b::least)));
            EXPECT_FALSE(d::float_opposite(tiny, tiny) || d::float_opposite(tiny, zero)
                         || d::float_opposite(half, half));
        }
    }

    // A spectrum's DC and Nyquist bins are real by their bits, with the thread's flush-to-zero bits set and
    // clear: an imaginary part of 0 of either sign is none, and a subnormal one is one, where a thread that
    // flushes would read it as zero. A subnormal in any other part is a finite part.
    // @relation(CAT-FFT-FIR-DESIGN-002, CAT-FFT-FIR-DESIGN-005, scope=function)
    TYPED_TEST(fir_table_bits, ASpectrumIsRealAtItsEndsByItsBits) {
        using b = bits_in<TypeParam>;
        for (const bool flushed : {true, false}) {
            const catenae_test::flush_to_zero_scope scope(flushed);
            SCOPED_TRACE(flushed);
            EXPECT_FALSE(spectrum_refused<TypeParam>(0U, 0U));
            EXPECT_FALSE(spectrum_refused<TypeParam>(b::below, 0U));
            EXPECT_FALSE(spectrum_refused<TypeParam>(0U, b::below));
            for (const auto part : {b::least, b::subnormal, b::below | b::least, b::below | b::subnormal}) {
                EXPECT_TRUE(spectrum_refused<TypeParam>(part, 0U)) << part;
                EXPECT_TRUE(spectrum_refused<TypeParam>(0U, part)) << part;
            }
        }
    }

} // namespace
