/// @file test_fft_fir_design.cpp
/// @brief fft_fir_design's contract (include/catenae/fft_fir_design.h).
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/fft.h"
#include "catenae/fft_fir_design.h"
#include "catenae/fir_design.h"
#include "catenae/sample_format.h"
#include "catenae/table_view.h"
#include "catenae_test/check_trap.h"
#include "catenae_test/fft_engines.h"
#include "fft_fir_tables.h"

namespace {

    template <typename T>
    class fft_fir_design_formats : public ::testing::Test {};

    using formats = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(fft_fir_design_formats, formats, );

    using catenae::fir_lowpass;
    using catenae::fir_phase;

    /// An FIR design by whichever from_spec() its size takes, into storage of its own.
    template <typename S, std::size_t Taps, fir_phase Phase = fir_phase::linear>
    catenae::fir_design<S, Taps, Phase> taps_of(const fir_lowpass& spec) {
        using d = catenae::fir_design<S, Taps, Phase>;
        if constexpr (d::holds_by_value) {
            const auto made = d::from_spec(spec);
            EXPECT_TRUE(made.has_value());
            return *made;
        }
        else {
            static std::array<typename d::coefficient_type, Taps> table{};
            static std::array<double, d::workspace_size>          workspace{};
            const auto made = d::from_spec(spec, catenae::span<typename d::coefficient_type, Taps>(table),
                                           catenae::span<double, d::workspace_size>(workspace));
            EXPECT_TRUE(made.has_value());
            return *made;
        }
    }

    /// The storage one spectrum is made into, and the design that views it.
    template <typename D>
    struct spectrum {
        std::vector<typename D::bin_type>     table = std::vector<typename D::bin_type>(D::bins);
        std::vector<catenae::complex<double>> work  = std::vector<catenae::complex<double>>(D::workspace_size);

        catenae::expected<D, catenae::status> from_taps(const typename D::taps_type& taps) {
            return D::from_taps(
                taps, catenae::span<typename D::bin_type, D::bins>(table.data(), D::bins),
                catenae::span<catenae::complex<double>, D::workspace_size>(work.data(), D::workspace_size));
        }
    };

    /// x in V, rounded once where V is narrower.
    template <typename V>
    V as(double x) {
        if constexpr (std::is_same<V, double>::value) {
            return x;
        }
        else {
            return static_cast<V>(x);
        }
    }

    /// Whether two values are one, bit for bit.
    template <typename V>
    bool same_bits(V a, V b) {
        return std::memcmp(&a, &b, sizeof a) == 0;
    }

    // @relation(CAT-FFT-FIR-DESIGN-001, scope=function)
    TYPED_TEST(fft_fir_design_formats, TheSpectrumIsTheTapsForwardTimesTwoOverN) {
        using v                    = catenae::storage_t<TypeParam>;
        constexpr std::size_t taps = 63;
        using d                    = catenae::fft_fir_design<TypeParam, taps, 64>;
        const auto  h              = taps_of<TypeParam, taps>(fir_lowpass{0.1, 60.0});
        spectrum<d> store;
        const auto  made = store.from_taps(h);
        ASSERT_TRUE(made.has_value());
        // The same in the test: the taps widened, zero-padded to 128, the double forward, 1/64.
        std::array<catenae::complex<double>, d::bins> want{};
        for (std::size_t k = 0; k < taps; ++k) {
            (k % 2 == 0 ? want[k / 2].re : want[k / 2].im) = static_cast<double>(h.table()[k]);
        }
        catenae_test::fft_forward<double, 128>(want);
        for (std::size_t k = 0; k < d::bins; ++k) {
            EXPECT_TRUE(same_bits(made->table()[k].re, as<v>(want[k].re / 64.0))) << "bin " << k;
            EXPECT_TRUE(same_bits(made->table()[k].im, as<v>(want[k].im / 64.0))) << "bin " << k;
        }
        // DC and Nyquist are real; the latency is the taps design's.
        EXPECT_TRUE(same_bits(made->table()[0].im, v{0}));
        EXPECT_TRUE(same_bits(made->table()[64].im, v{0}));
        EXPECT_FLOAT_EQ(made->latency().nominal, 31.0f);
        EXPECT_FLOAT_EQ(made->latency().deviation, 0.0f);
        // An FIR of any taps keeps its design's latency.
        using any_d        = catenae::fft_fir_any_design<TypeParam, taps, 64>;
        const auto      ha = taps_of<TypeParam, taps, fir_phase::any>(fir_lowpass{0.1, 60.0});
        spectrum<any_d> any_store;
        const auto      any = any_store.from_taps(ha);
        ASSERT_TRUE(any.has_value());
        EXPECT_FLOAT_EQ(any->latency().nominal, ha.latency().nominal);
        EXPECT_TRUE(catenae::holds_view<d>::value);
    }

    // @relation(CAT-FFT-FIR-DESIGN-001, scope=function)
    TEST(fft_fir_design, MakeRefusesASpectrumThatDoesNotFit) {
        // 17 taps at FLT_MAX at a hop of 16: DC is 17/16 of FLT_MAX, past float.
        using d = catenae::fft_fir_design<float, 17, 16>;
        std::array<float, 17> big{};
        big.fill(std::numeric_limits<float>::max());
        const auto  h = catenae::fir_design<float, 17>::from_table(big);
        spectrum<d> store;
        const auto  made = store.from_taps(h);
        ASSERT_FALSE(made.has_value());
        EXPECT_EQ(made.error(), catenae::status::out_of_range);
    }

    // @relation(CAT-FFT-FIR-DESIGN-001, scope=function)
    TEST(fft_fir_design, ATableDesignIsWhatMakeGives) {
        // examples/fft_fir_tables.h, constants the generator printed from from_spec() and from_taps()
        // on the hosted Linux leg: bit for bit there, and within a float ulp a tap, so within 2^-21
        // of the largest bin, wherever another libm rounds the double Kaiser design otherwise.
        const auto h = taps_of<float, 255>(fir_lowpass{0.1, 80.0});
        for (std::size_t k = 0; k < 255; ++k) {
            const float t = example::long_lowpass.table()[k];
            const float m = h.table()[k];
            EXPECT_TRUE(t >= std::nextafter(m, -1.0f) && t <= std::nextafter(m, 1.0f)) << "tap " << k;
        }
        using d = catenae::fft_fir_design<float, 255, 256>;
        spectrum<d> store;
        const auto  made = store.from_taps(h);
        ASSERT_TRUE(made.has_value());
        float largest = 0.0f;
        for (const catenae::complex<float>& b : example::long_lowpass_fft.table()) {
            largest = std::max({largest, std::fabs(b.re), std::fabs(b.im)});
        }
        const float within = largest * 0x1p-21f;
        for (std::size_t k = 0; k < d::bins; ++k) {
            EXPECT_LE(std::fabs(example::long_lowpass_fft.table()[k].re - made->table()[k].re), within) << "bin " << k;
            EXPECT_LE(std::fabs(example::long_lowpass_fft.table()[k].im - made->table()[k].im), within) << "bin " << k;
        }
        EXPECT_FLOAT_EQ(example::long_lowpass_fft.latency().nominal, 127.0f);
    }

    // @relation(CAT-FFT-FIR-DESIGN-002, scope=function)
    TEST(fft_fir_design, FromTableAcceptsItsOwnBitForBit) {
        using d            = catenae::fft_fir_design<float, 255, 256>;
        const d     again  = d::from_table(example::long_lowpass_spectrum);
        constexpr d in_rom = d::from_table(example::long_lowpass_spectrum); // a constant: checked as it compiles
        EXPECT_EQ(again.data(), example::long_lowpass_spectrum.data());     // a view, not a copy
        EXPECT_EQ(in_rom.data(), example::long_lowpass_spectrum.data());
        static_assert(sizeof(d) == sizeof(void*), "a linear-phase design is its view alone");
    }

    // @relation(CAT-FFT-FIR-DESIGN-002, scope=function)
    TEST(fft_fir_design, FromTableRefusesWhatIsNoRealFiltersSpectrum) {
        using d  = catenae::fft_fir_design<float, 3, 2>;
        using ad = catenae::fft_fir_any_design<float, 3, 2>;
        static std::array<catenae::complex<float>, 3> t{};
        t = {{{0.5f, 0.0f}, {0.25f, -0.25f}, {0.0f, 0.0f}}};
        EXPECT_FLOAT_EQ(d::from_table(t).table()[1].im, -0.25f); // a real filter's: accepted
        t[0].im = 1e-30f;                                        // DC is not real
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(t)));
        t[0].im = 0.0f;
        t[2].im = -1e-30f; // nor Nyquist
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(t)));
        t[2].im = 0.0f;
        t[1].re = std::numeric_limits<float>::quiet_NaN(); // a part not finite
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(t)));
        t[1].re = std::numeric_limits<float>::infinity();
        CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(d::from_table(t)));
        t[1].re = 0.25f;
        EXPECT_FLOAT_EQ(ad::from_table(t, {1.0f, 0.5f}).latency().deviation, 0.5f);
        // The nominal latency is finite, of either sign; the deviation finite and not negative.
        constexpr float k_inf = std::numeric_limits<float>::infinity();
        constexpr float k_nan = std::numeric_limits<float>::quiet_NaN();
        EXPECT_FLOAT_EQ(ad::from_table(t, {-1.0f, 0.0f}).latency().nominal, -1.0f);
        for (const catenae::stage_latency refused :
             {catenae::stage_latency{k_nan, 0.0f}, catenae::stage_latency{k_inf, 0.0f},
              catenae::stage_latency{-k_inf, 0.0f}, catenae::stage_latency{-1.0f, -0.25f},
              catenae::stage_latency{1.0f, k_nan}, catenae::stage_latency{1.0f, k_inf}}) {
            CATENAE_EXPECT_CHECK(catenae::check::table_rejected, static_cast<void>(ad::from_table(t, refused)));
        }
    }

    // @relation(CAT-FFT-FIR-DESIGN-003, scope=function)
    TEST(fft_fir_design, TheBlockIsAPowerOfTwoAtLeastTapsLessOne) {
        static_assert(catenae::fft_fir_hop_for(1) == 16 && catenae::fft_fir_hop_for(17) == 16, "at least 16");
        static_assert(catenae::fft_fir_hop_for(18) == 32 && catenae::fft_fir_hop_for(255) == 256, "taps - 1");
        static_assert(catenae::fft_fir_hop_for(257) == 256 && catenae::fft_fir_hop_for(258) == 512, "or more");
        static_assert(catenae::detail::fft_fir_hop_ok(3, 2) && catenae::detail::fft_fir_hop_ok(32769, 32768),
                      "2 to 32,768");
        static_assert(!catenae::detail::fft_fir_hop_ok(4, 2) && !catenae::detail::fft_fir_hop_ok(1, 1)
                          && !catenae::detail::fft_fir_hop_ok(1, 48) && !catenae::detail::fft_fir_hop_ok(1, 65536),
                      "a power of two from 2 to 32,768, at least taps - 1");
        static_assert(catenae::max_fft_fir_hop == 32768, "the longest transform with tables, halved");
        using d = catenae::fft_fir_design<double, 33, 32>;
        static_assert(d::length == 64 && d::bins == 33, "N = 2 Hop, Hop + 1 bins");
        static_assert(d::workspace_size == 33 + catenae::fft_scratch_size<double>(64),
                      "the bins, and the scratch the double engine takes");
        SUCCEED();
    }

    // ---- the fixed-point designs: q31 and Q4.27 ----

    // In q31 and Q4.27 the spectrum is the taps' forward unscaled,
    // in Q2.29, each part the double rounded once, half away from zero; Q4.27's is q31's.
    // @relation(CAT-FFT-FIR-DESIGN-001, scope=function)
    TEST(fft_fir_design_fixed, TheSpectrumIsTheTapsForwardInQ229) {
        constexpr std::size_t taps = 63;
        using d31                  = catenae::fft_fir_design<catenae::q31, taps, 64>;
        using d27                  = catenae::fft_fir_design<catenae::q4_27, taps, 64>;
        const auto    h31          = taps_of<catenae::q31, taps>(fir_lowpass{0.1, 60.0});
        const auto    h27          = taps_of<catenae::q4_27, taps>(fir_lowpass{0.1, 60.0});
        spectrum<d31> s31;
        spectrum<d27> s27;
        const auto    m31 = s31.from_taps(h31);
        const auto    m27 = s27.from_taps(h27);
        ASSERT_TRUE(m31.has_value() && m27.has_value());
        // The same Q1.30 taps as doubles, exactly, through the double design: its spectrum times
        // the hop is the forward itself, exactly (a power of two).
        std::array<double, taps> exact{};
        for (std::size_t k = 0; k < taps; ++k) {
            exact[k] = static_cast<double>(h31.table()[k]) / 1073741824.0;
        }
        using dd = catenae::fft_fir_design<double, taps, 64>;
        spectrum<dd> sd;
        const auto   md = sd.from_taps(catenae::fir_design<double, taps>::from_table(exact));
        ASSERT_TRUE(md.has_value());
        for (std::size_t k = 0; k <= 64; ++k) {
            const double re = std::round(md->table()[k].re * 64.0 * 536870912.0); // half away from zero
            const double im = std::round(md->table()[k].im * 64.0 * 536870912.0);
            ASSERT_EQ(m31->table()[k].re, static_cast<std::int32_t>(re)) << k;
            ASSERT_EQ(m31->table()[k].im, static_cast<std::int32_t>(im)) << k;
            ASSERT_EQ(m27->table()[k].re, m31->table()[k].re) << k;
            ASSERT_EQ(m27->table()[k].im, m31->table()[k].im) << k;
        }
        EXPECT_EQ(m31->table()[0].im, 0);
        EXPECT_EQ(m31->table()[64].im, 0);
        // A unity-gain low-pass: DC within a few LSB of 1.0, 2^29.
        EXPECT_NEAR(static_cast<double>(m31->table()[0].re), 536870912.0, 64.0);
    }

    // In Q2.29 a part of 4 or more does not fit.
    // @relation(CAT-FFT-FIR-DESIGN-004, scope=function)
    TEST(fft_fir_design_fixed, MakeRefusesAPartOfFourOrMore) {
        using d = catenae::fft_fir_design<catenae::q31, 5, 16>;
        // Five taps of 1.0 (Q1.30): DC is 5.
        constexpr std::array<std::int32_t, 5> five{1073741824, 1073741824, 1073741824, 1073741824, 1073741824};
        spectrum<d>                           store;
        const auto made = store.from_taps(catenae::fir_design<catenae::q31, 5>::from_table(five));
        ASSERT_FALSE(made.has_value());
        EXPECT_EQ(made.error(), catenae::status::out_of_range);
        // Three of 1.0 and two of 0.25: DC is 3.5, which fits.
        constexpr std::array<std::int32_t, 5> fits{268435456, 1073741824, 1073741824, 1073741824, 268435456};
        const auto ok = store.from_taps(catenae::fir_design<catenae::q31, 5>::from_table(fits));
        ASSERT_TRUE(ok.has_value());
        EXPECT_EQ(ok->table()[0].re, 1879048192); // 3.5 in Q2.29
    }

    // In q31 from_table takes its own spectrum, bit for bit, and
    // refuses an imaginary DC or Nyquist.
    // @relation(CAT-FFT-FIR-DESIGN-002, scope=function)
    TEST(fft_fir_design_fixed, FromTableChecksDcAndNyquist) {
        using d = catenae::fft_fir_design<catenae::q31, 15, 16>;
        spectrum<d> store;
        const auto  made = store.from_taps(taps_of<catenae::q31, 15>(fir_lowpass{0.2, 40.0}));
        ASSERT_TRUE(made.has_value());
        std::array<catenae::complex<std::int32_t>, 17> table{};
        std::copy(made->table().begin(), made->table().end(), table.begin());
        const d again = d::from_table(catenae::table_view<catenae::complex<std::int32_t>, 17>(table));
        EXPECT_EQ(std::memcmp(again.data(), made->data(), sizeof table), 0);
        table[0].im = 1;
        CATENAE_EXPECT_CHECK(
            catenae::check::table_rejected,
            static_cast<void>(d::from_table(catenae::table_view<catenae::complex<std::int32_t>, 17>(table))));
        table[0].im  = 0;
        table[16].im = -1;
        CATENAE_EXPECT_CHECK(
            catenae::check::table_rejected,
            static_cast<void>(d::from_table(catenae::table_view<catenae::complex<std::int32_t>, 17>(table))));
    }

} // namespace
