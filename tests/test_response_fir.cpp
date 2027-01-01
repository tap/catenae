/// @file test_response_fir.cpp
/// @brief An FIR's design and an FFT FIR's read at a frequency (include/catenae/response.h and
/// include/catenae/fft_fir_response.h), against their taps' own sums in long double.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cfloat>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <limits>
#include <type_traits>
#include <utility>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad_design.h"
#include "catenae/fft_fir.h"
#include "catenae/fft_fir_response.h"
#include "catenae/fir.h"
#include "catenae/response.h"
#include "catenae_test/fft_engines.h"
#include "response_support.h"

namespace {

    using catenae::complex;
    using catenae::fir_design;
    using catenae::fir_phase;
    using catenae::group_delay_at;
    using catenae::q15;
    using catenae::q31;
    using catenae::q4_27;
    using catenae::response_at;
    using response_support::against_wide;
    using response_support::bits_of;
    using response_support::numbers;
    using response_support::wide;
    using response_support::wide_complex;

    template <typename T>
    class response_fir_formats : public ::testing::Test {};
    using formats = ::testing::Types<float, double, q15, q31, q4_27>;
    TYPED_TEST_SUITE(response_fir_formats, formats, );

    template <typename T>
    class response_fir_readings : public ::testing::Test {};
    using readings = ::testing::Types<float, double>;
    TYPED_TEST_SUITE(response_fir_readings, readings, );

    /// The taps' sum and the delay of it at f: each turn's angle from a whole number of cycles, so
    /// that a late tap's keeps its digits.
    struct tap_sums {
        wide_complex h;
        wide_complex ramped; // each term times its frame
        wide         delay;
        wide         sizes; // the taps' magnitudes, added
    };

    template <typename S, typename C>
    tap_sums sums_of(const C* taps, std::size_t count, wide f) {
        const wide   unit   = 1 / static_cast<wide>(catenae::sample_traits<catenae::storage_t<S>>::coeff_scale);
        wide_complex h      = 0;
        wide_complex ramped = 0;
        wide         sizes  = 0;
        for (std::size_t k = 0; k < count; ++k) {
            const wide         turns = f * static_cast<wide>(k);
            const wide         angle = -2 * response_support::k_pi * (turns - std::round(turns));
            const wide         tap   = static_cast<wide>(taps[k]) * unit;
            const wide_complex term(tap * std::cos(angle), tap * std::sin(angle));
            h += term;
            ramped += term * static_cast<wide>(k);
            sizes += std::fabs(tap);
        }
        return {h, ramped, std::norm(h) > 0 ? (ramped / h).real() : wide{0}, sizes};
    }

    /// A design of `taps`, which it may view.
    template <typename S, std::size_t Taps>
    fir_design<S, Taps, fir_phase::any>
    design_of(const std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps>& taps) {
        using design = fir_design<S, Taps, fir_phase::any>;
        if constexpr (design::holds_by_value) {
            return design::from_table(taps, {0.0f, 0.0f});
        }
        else {
            return design::from_table(catenae::table_view<typename design::coefficient_type, Taps>(taps), {0.0f, 0.0f});
        }
    }

    /// Taps that do not mirror. A late tap's turn is Taps times its first's, and a sum of white taps is
    /// a small part of their magnitudes: each is harder on a reading than a decaying response.
    enum class shape { decaying, late, white, windowed };

    constexpr std::array<shape, 4> k_shapes = {shape::decaying, shape::late, shape::white, shape::windowed};

    template <typename S, std::size_t Taps>
    std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> taps_of(shape         kind,
                                                                                             std::uint64_t seed) {
        std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> out{};
        numbers                                                                          draw(seed);
        for (std::size_t k = 0; k < Taps; ++k) {
            const auto n     = static_cast<double>(k + 1);
            const auto count = static_cast<double>(Taps);
            double     tap   = 0.0;
            switch (kind) {
            case shape::decaying:
                tap = (0.6 * std::sin(0.3 * n) / n + 2e-4 * (draw.next() - 0.5)) * std::exp(-6.0 * n / count);
                break;
            case shape::late:
                tap = (k + 1 == Taps ? 0.7 : 1e-3 * (draw.next() - 0.5));
                break;
            case shape::white:
                tap = 1.6 * (draw.next() - 0.5) / std::sqrt(count);
                break;
            case shape::windowed: { // a Hann-windowed low-pass at a tenth of the rate, its first tap moved
                const double from  = n - 0.5 * (count + 1.0);
                const double angle = 2.0 * static_cast<double>(response_support::k_pi) * 0.1 * from;
                const double sinc  = std::fabs(from) < 0.25 ? 0.2 : 0.2 * std::sin(angle) / angle;
                tap = sinc * (0.5 + 0.5 * std::cos(2.0 * static_cast<double>(response_support::k_pi) * from / count))
                      + (k == 0 ? 1e-3 : 0.0);
                break;
            }
            }
            out[k] = catenae::sample_traits<catenae::storage_t<S>>::make_coeff(tap);
        }
        return out;
    }

    /// The errors of readings against the taps' sums.
    struct errors {
        wide response = 0; // over the taps' magnitudes added
        wide delay    = 0; // over the larger of a frame and itself, where the response is -60 dB of them
    };

    template <typename S, typename R, std::size_t Taps>
    errors read_all(std::uint64_t seed, int points) {
        static std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> taps;
        errors                                                                                  worst;
        for (const shape kind : k_shapes) {
            taps              = taps_of<S, Taps>(kind, seed);
            const auto design = design_of<S, Taps>(taps);
            for (int i = 0; i <= points; ++i) {
                const auto f =
                    static_cast<R>(0.5 * (i == 0 ? 0.0 : std::pow(1e-4, 1.0 - static_cast<double>(i) / points)));
                const tap_sums   want = sums_of<S>(taps.data(), Taps, static_cast<wide>(f));
                const complex<R> got  = response_at(design, f);
                const wide off = std::abs(wide_complex(static_cast<wide>(got.re), static_cast<wide>(got.im)) - want.h);
                worst.response = std::fmax(worst.response, off / want.sizes);
                if (std::abs(want.h) > 1e-3L * want.sizes) {
                    worst.delay =
                        std::fmax(worst.delay, std::fabs(static_cast<wide>(group_delay_at(design, f)) - want.delay)
                                                   / std::fmax(wide{1}, std::fabs(want.delay)));
                }
            }
        }
        return worst;
    }

    // An FIR's design reads as the sum over its taps, in every format, and its delay, where the taps
    // do not mirror, as what the taps' sums give: taps that decay, one late tap, white taps and a
    // windowed low-pass, at 63 taps and at 1,023, whose errors a plain sum would grow with.
    // @relation(CAT-RESPONSE-013, CAT-RESPONSE-019, scope=function)
    TYPED_TEST(response_fir_formats, AnFirReadsAsTheSumOfItsTaps) {
        using sample = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const int points = 6;
#else
        const int points = 200;
#endif
        const errors exact  = read_all<sample, double, 63>(3, points);
        const errors whole  = read_all<sample, double, 1023>(5, points);
        const errors brief  = read_all<sample, float, 63>(3, points);
        const errors extent = read_all<sample, float, 1023>(5, points);
        std::printf("63 taps in double within %.3Lg, their delay %.3Lg; 1,023 %.3Lg and %.3Lg; 63 in float %.3Lg and "
                    "%.3Lg; 1,023 in float %.3Lg and %.3Lg\n",
                    exact.response, exact.delay, whole.response, whole.delay, brief.response, brief.delay,
                    extent.response, extent.delay);
        EXPECT_LT(exact.response, against_wide(1e-14L, 1e-13L));
        EXPECT_LT(exact.delay, against_wide(1e-12L, 1e-10L));
        EXPECT_LT(whole.response, against_wide(1e-13L, 1e-12L));
        EXPECT_LT(whole.delay, against_wide(1e-11L, 1e-9L));
        EXPECT_LT(brief.response, 1e-7L);
        EXPECT_LT(brief.delay, 1e-6L);
        EXPECT_LT(extent.response, 1e-7L);
        EXPECT_LT(extent.delay, 1e-6L);
    }

    // Taps that mirror each other have their centre's delay at every frequency, on their zeros and
    // off them, whatever the design says of its phase: a mean of 64 reads 31.5 at each of its zeros, and
    // so do a symmetric and an antisymmetric FIR. The taps' own sums say the same where they can.
    // @relation(CAT-RESPONSE-014, scope=function)
    TYPED_TEST(response_fir_readings, MirroredTapsReadTheirCentre) {
        using real = TypeParam;
        std::array<real, 64> mean{};
        mean.fill(static_cast<real>(0.015625));
        const auto averaged = design_of<real, 64>(mean);
        for (int i = 0; i <= 64; ++i) {
            const real f = static_cast<real>(i) / static_cast<real>(128);
            EXPECT_EQ(group_delay_at(averaged, f), static_cast<real>(31.5)) << i;
            if (i % 2 == 0 && i > 0) {
                const complex<real> h = response_at(averaged, f);
                EXPECT_LT(std::hypot(h.re, h.im), static_cast<real>(1e-5)) << i;
            }
        }
        const std::array<real, 5> even   = {1, static_cast<real>(-0.3), static_cast<real>(0.1), static_cast<real>(-0.3),
                                            1};
        const std::array<real, 4> odd    = {1, static_cast<real>(0.25), static_cast<real>(-0.25), -1};
        const auto                linear = fir_design<real, 5, fir_phase::linear>::from_table(even);
        const auto                any    = design_of<real, 4>(odd);
        for (const real f : {real{0}, static_cast<real>(0.07), static_cast<real>(0.23), static_cast<real>(0.5)}) {
            EXPECT_EQ(group_delay_at(linear, f), real{2});
            EXPECT_EQ(group_delay_at(any, f), static_cast<real>(1.5));
            EXPECT_NEAR(static_cast<double>(sums_of<real>(even.data(), 5, static_cast<wide>(f)).delay), 2.0, 1e-12);
        }
        EXPECT_EQ(bits_of(static_cast<float>(group_delay_at(linear, real{0}))), bits_of(linear.latency().nominal));
    }

    /// Where zeros of the circle are put: one or a pair, of a factor of whole numbers.
    struct place {
        wide               at;
        std::array<int, 3> factor;
        double             frames; // what one factor on the circle has for a delay, everywhere
    };

    constexpr std::array<place, 5> k_places = {{{0.0L, {1, -1, 0}, 0.5},
                                                {0.5L, {1, 1, 0}, 0.5},
                                                {0.25L, {1, 0, 1}, 1.0},
                                                {1.0L / 3.0L, {1, 1, 1}, 1.0},
                                                {1.0L / 6.0L, {1, -1, 1}, 1.0}}};

    /// Whole numbers, drawn, and the same with a place's factor in them `zeros` times over: no tap
    /// is rounded, so their zeros are on the circle.
    template <std::size_t Taps>
    struct zeroed {
        std::array<double, Taps> taps{};
        std::array<double, Taps> rest{}; // and 0 after its own
        double                   frames;

        zeroed(numbers& draw, const place& where, int zeros)
        : frames(where.frames * zeros) {
            const std::size_t length = Taps - static_cast<std::size_t>(zeros) * (where.factor[2] != 0 ? 2U : 1U);
            for (std::size_t k = 0; k < length; ++k) {
                rest[k] = k == 0 ? 90.0 : std::floor(120.0 * draw.next()) - 60.0;
            }
            taps = rest;
            for (int z = 0; z < zeros; ++z) {
                for (std::size_t k = Taps; k-- > 0;) {
                    taps[k] +=
                        (k >= 1 ? where.factor[1] * taps[k - 1] : 0.0) + (k >= 2 ? where.factor[2] * taps[k - 2] : 0.0);
                }
            }
        }

        /// The delay, the zeros' apart; `clear` false where the rest is itself near a zero.
        tap_sums rest_at(wide f, bool& clear) const {
            const tap_sums sums = sums_of<double>(rest.data(), Taps, f);
            clear               = std::abs(sums.h) > 0.01L * sums.sizes;
            return sums;
        }
    };

    template <typename R, std::size_t Taps>
    fir_design<R, Taps, fir_phase::any> made_of(const std::array<double, Taps>& taps) {
        static std::array<R, Taps> held;
        for (std::size_t k = 0; k < Taps; ++k) {
            held[k] = static_cast<R>(taps[k]);
        }
        return design_of<R, Taps>(held);
    }

    /// The worst delay on zeros at DC, Nyquist and a quarter, which a type holds exactly: over the
    /// larger of a frame and the limit.
    template <typename R, std::size_t Taps>
    wide on_zeros(int drawn) {
        numbers draw(17);
        wide    worst = 0;
        for (std::size_t p = 0; p < 3; ++p) {
            for (int zeros = 1; zeros <= (p == 2 ? 5 : 7); ++zeros) {
                for (int i = 0; i < drawn; ++i) {
                    const zeroed<Taps> one(draw, k_places[p], zeros);
                    bool               clear = false;
                    const wide         limit =
                        one.rest_at(static_cast<wide>(k_places[p].at), clear).delay + static_cast<wide>(one.frames);
                    const auto design = made_of<R, Taps>(one.taps);
                    const auto at     = static_cast<R>(k_places[p].at);
                    if (clear) {
                        worst = std::fmax(worst, std::fabs(static_cast<wide>(group_delay_at(design, at)) - limit)
                                                     / std::fmax(wide{1}, std::fabs(limit)));
                    }
                }
            }
        }
        return worst;
    }

    // On a zero of the circle an FIR whose taps do not mirror reads the limit of its delay, with one
    // zero there and up to seven, at 15 taps and at 1,023, whose delays are thousands of frames.
    // @relation(CAT-RESPONSE-014, scope=function)
    TYPED_TEST(response_fir_readings, OnAZeroAnFirReadsItsLimit) {
        using real = TypeParam;
#if defined(CATENAE_TEST_EMULATED)
        const int drawn = 1;
#else
        const int drawn = 40;
#endif
        const std::array<wide, 4> worst = {on_zeros<real, 15>(drawn), on_zeros<real, 63>(drawn),
                                           on_zeros<real, 255>(drawn), on_zeros<real, 1023>(drawn)};
        std::printf("on zeros of the circle in %s: the delay within %.3Lg, %.3Lg, %.3Lg and %.3Lg of itself at 15, 63, "
                    "255 and 1,023 taps\n",
                    std::is_same<real, float>::value ? "float" : "double", worst[0], worst[1], worst[2], worst[3]);
        for (const wide off : worst) {
            EXPECT_LT(off, (std::is_same<real, float>::value ? 1e-6L : against_wide(1e-12L, 1e-9L)));
        }
    }

    // A zero beside the circle and not on it has its own delay, as large as it is, and never the limit:
    // taps of 1, 0 and a step less than 1 read what a biquad with those words reads, a pair a
    // thousandth outside it -2,001.8 frames, and a sum of 1e-12 at DC, known and not 0, -1e12.
    // @relation(CAT-RESPONSE-014, scope=function)
    TYPED_TEST(response_fir_readings, BesideTheCircleAnFirReadsItsOwnDelay) {
        using real      = TypeParam;
        const auto c    = [](double x) { return static_cast<real>(x); };
        const auto taps = design_of<real, 3>({real{1}, real{0}, static_cast<real>(std::nextafterf(1.0f, 0.0f))});
        const auto row  = catenae::biquad_design<real, 1>::from_table(
            {{{real{1}, real{0}, static_cast<real>(std::nextafterf(1.0f, 0.0f)), real{0}, real{0}}}},
            catenae::biquad_numbers{});
        EXPECT_NEAR(static_cast<double>(group_delay_at(taps, c(0.25))), -33554430.0, 4.0);
        EXPECT_NEAR(static_cast<double>(group_delay_at(row, c(0.25))), -33554430.0, 4.0);
        const std::array<real, 5> beside = {c(1), c(0.5), c(1.251), c(0.5005), c(0.25025)};
        EXPECT_NEAR(static_cast<double>(group_delay_at(design_of<real, 5>(beside), c(0.25))), 2001.8, 0.2);
        EXPECT_NEAR(static_cast<double>(group_delay_at(design_of<real, 3>({c(1), c(-1), c(1e-12)}), c(0))) * -1e-12,
                    1.0, 1e-6);
        // Words in double read in float are read whole.
        const auto words = design_of<double, 3>({1.0, 0.0, std::nextafter(1.0, 0.0)});
        EXPECT_NEAR(static_cast<double>(group_delay_at(words, 0.25f)) / -1.80143985e16, 1.0, 1e-6);
        EXPECT_NEAR(group_delay_at(words, 0.25) / -1.80143985e16, 1.0, 1e-6);
    }

    // Two zeros close together beside the circle: (1 - z)^2 times whole numbers, its last tap a step of
    // float less, whose zeros stand 1e-5 of the rate from DC and 3.4e-9 off the circle. Swept over them, the
    // delay reaches thousands of frames, and a reading in float is each point's own.
    // @relation(CAT-RESPONSE-014, scope=function)
    TEST(response_fir, BesideAPairOfZerosAFloatReadingIsItsOwn) {
        const auto design = design_of<float, 5>({23, -131, 197, -93, std::nextafterf(4.0f, 0.0f)});
        const std::array<std::pair<float, double>, 6> own = {{{4.99999987e-06f, 5.91915188},
                                                              {7.99999998e-06f, 20.5124646},
                                                              {9.99999975e-06f, 2091.97404},
                                                              {1.20000004e-05f, 29.5013639},
                                                              {1.99999995e-05f, 3.33038873},
                                                              {4.99999987e-05f, 2.40658657}}};
        for (const auto& [f, delay] : own) {
            EXPECT_NEAR(static_cast<double>(group_delay_at(design, f)) / delay, 1.0, 1e-5) << f;
            EXPECT_NEAR(group_delay_at(design, static_cast<double>(f)) / delay, 1.0, 1e-8) << f;
        }
    }

    // Taps of any size read as well as those near 1: an FIR times each power of two from 2^-124 to 2^126 has
    // the delay it has times 1 and its response times the power.
    // @relation(CAT-RESPONSE-013, scope=function)
    TYPED_TEST(response_fir_readings, TapsOfAnySizeReadAsThoseNearOne) {
        using real                      = TypeParam;
        const std::array<float, 3> taps = {1.0f, -0.25f, 1.9f};
        const auto                 f    = static_cast<real>(0.1);
        const real                 own  = group_delay_at(design_of<float, 3>(taps), f);
        const complex<real>        h    = response_at(design_of<float, 3>(taps), f);
        for (int e = -124; e <= 126; ++e) {
            const auto design =
                design_of<float, 3>({std::ldexp(taps[0], e), std::ldexp(taps[1], e), std::ldexp(taps[2], e)});
            const complex<real> read = response_at(design, f);
            EXPECT_NEAR(static_cast<double>(group_delay_at(design, f)), static_cast<double>(own), 1e-6) << e;
            EXPECT_NEAR(std::ldexp(static_cast<double>(read.re), -e), static_cast<double>(h.re), 1e-6) << e;
            EXPECT_NEAR(std::ldexp(static_cast<double>(read.im), -e), static_cast<double>(h.im), 1e-6) << e;
        }
    }

    /// Which taps of an FIR with zeros on the circle are moved by a step of its type, its zeros with them.
    enum class moved { none, one, all };

    constexpr std::array<moved, 3> k_moves = {moved::none, moved::one, moved::all};

    /// An FIR with zeros on the circle or a hair off it, and its delay by closed form: the rest's sums times
    /// each factor's, e^(-j theta frames) times a real number that is 0 at the zeros, or j times it, and
    /// then what the moves add. No part of it is a sum that cancels.
    template <typename R, std::size_t Taps>
    struct near_zeros {
        zeroed<Taps>           one;
        place                  where;
        int                    zeros;
        std::array<R, Taps>    taps{};
        std::array<wide, Taps> steps{};

        near_zeros(numbers& draw, const place& at, int count, moved how)
        : one(draw, at, count)
        , where(at)
        , zeros(count) {
            const auto only = static_cast<std::size_t>(draw.next() * static_cast<double>(Taps));
            for (std::size_t k = 0; k < Taps; ++k) {
                const R whole = static_cast<R>(one.taps[k]);
                taps[k]       = whole;
                if (how == moved::all || (how == moved::one && k == only)) {
                    taps[k] = std::nextafter(whole, static_cast<R>(draw.next() < 0.5 ? -1e9 : 1e9));
                }
                steps[k] = static_cast<wide>(taps[k]) - static_cast<wide>(whole);
            }
        }

        /// The sums at f and the taps' magnitudes added.
        tap_sums at(wide f) const {
            const wide b      = 2 * response_support::k_pi * (f - where.at);
            const wide middle = where.factor[1];
            const bool pair   = where.factor[2] != 0;
            const wide half   = std::sin(b / 2);
            const wide root   = std::sqrt(4 - middle * middle);
            const wide size   = pair ? 2 * middle * half * half - root * std::sin(b) : -2 * middle * half;
            const wide slope  = pair ? middle * std::sin(b) - root * std::cos(b) : -middle * std::cos(b / 2);
            const auto turn   = [f](wide n) {
                return std::polar(wide{1}, -2 * response_support::k_pi * std::remainder(f * n, wide{1}));
            };
            const wide_complex unit =
                turn(static_cast<wide>(where.frames)) * (!pair && middle < 0 ? wide_complex(0, 1) : wide_complex(1, 0));
            const wide_complex h    = unit * size;
            const wide_complex late = unit * wide_complex(static_cast<wide>(where.frames) * size, slope);
            tap_sums           out  = sums_of<double>(one.rest.data(), Taps, f);
            for (int z = 0; z < zeros; ++z) {
                out.ramped = out.ramped * h + out.h * late;
                out.h *= h;
            }
            out.sizes = 0;
            bool off  = false; // the circle, where a zero adds half a frame and no more
            for (std::size_t k = 0; k < Taps; ++k) {
                const wide_complex step = steps[k] * turn(static_cast<wide>(k));
                off                     = off || !response_support::is_zero(steps[k]);
                out.h += step;
                out.ramped += step * static_cast<wide>(k);
                out.sizes += std::fabs(static_cast<wide>(taps[k]));
            }
            out.delay = off ? (out.ramped / out.h).real() : out.delay + static_cast<wide>(one.frames);
            return out;
        }
    };

    /// The worst delays beside zeros, over the larger of a frame and itself, by the response's level under
    /// the taps' magnitudes added: -100 dB or more, to -120, to -140, to -240 and below.
    struct by_level {
        static constexpr std::array<double, 4> k_from = {-100.0, -120.0, -140.0, -240.0};
        std::array<wide, 5>                    worst{};

        void add(const tap_sums& want, wide got) {
            const double level = response_support::decibels(std::abs(want.h) / want.sizes);
            std::size_t  band  = 0;
            while (band < k_from.size() && level < k_from[band]) {
                ++band;
            }
            worst[band] =
                std::fmax(worst[band], std::fabs(got - want.delay) / std::fmax(wide{1}, std::fabs(want.delay)));
        }

        void print(const char* type, std::size_t taps) const {
            std::printf(
                "beside zeros in %s, %zu taps: the delay within %.2Lg of itself to -100 dB, %.2Lg to -120, %.2Lg to "
                "-140, %.2Lg to -240 and %.2Lg below\n",
                type, taps, worst[0], worst[1], worst[2], worst[3], worst[4]);
        }
    };

    /// One, two and three zeros at each place, on the circle and with their taps moved.
    template <typename R, std::size_t Taps>
    by_level beside_zeros(int drawn) {
#if defined(CATENAE_TEST_EMULATED)
        const int points = 16;
#else
        const int points = 60;
#endif
        numbers  draw(23);
        by_level out;
        for (const place& where : k_places) {
            for (int i = 0; i < 9 * drawn; ++i) {
                const int zeros = 1 + i % 3;
                if (Taps < 2U + static_cast<std::size_t>(zeros) * (where.factor[2] != 0 ? 2U : 1U)) {
                    continue;
                }
                const near_zeros<R, Taps> one(draw, where, zeros,
                                              k_moves[static_cast<std::size_t>(i / 3) % k_moves.size()]);
                const auto                design = design_of<R, Taps>(one.taps);
                for (int j = 0; j < points; ++j) {
                    const double depth = std::is_same<R, float>::value ? -7.0 : -15.0;
                    const double away  = std::pow(10.0, -1.0 + (depth + 1.0) * (j + draw.next()) / points);
                    const auto   f     = static_cast<R>(static_cast<double>(where.at) + (j % 2 == 0 ? away : -away));
                    out.add(one.at(static_cast<wide>(f)), static_cast<wide>(group_delay_at(design, f)));
                }
            }
        }
        return out;
    }

    // A limit: beside zeros of the circle, or a hair off it, a reading in float has fewer digits the
    // further the response is under the taps' magnitudes added, and below -140 dB none to count on; a reading
    // in double has them to -240.
    // @relation(CAT-RESPONSE-020, scope=function)
    TEST(response_fir, BesideZerosAFloatReadingIsCoarse) {
#if defined(CATENAE_TEST_EMULATED)
        const int drawn = 1;
#else
        const int drawn = 12;
#endif
        const auto held = [](const by_level& read, const char* type, std::size_t taps,
                             const std::array<wide, 4>& most) {
            read.print(type, taps);
            for (std::size_t i = 0; i < most.size(); ++i) {
                EXPECT_LT(read.worst[i], most[i]) << type << " " << taps << " " << i;
            }
        };
        const std::array<wide, 4> brief = {2e-4L, 5e-3L, 0.2L, std::numeric_limits<wide>::infinity()};
        held(beside_zeros<float, 5>(4 * drawn), "float", 5, brief);
        held(beside_zeros<float, 31>(drawn), "float", 31, brief);
        held(beside_zeros<float, 255>(drawn), "float", 255, brief);
        if constexpr (LDBL_MANT_DIG > DBL_MANT_DIG) { // 1/3 and 1/6 of the rate are not held to a double's own place
            const std::array<wide, 4> exact = {1e-3L, 1e-3L, 1e-3L, 1e-3L};
            held(beside_zeros<double, 5>(4 * drawn), "double", 5, exact);
            held(beside_zeros<double, 31>(drawn), "double", 31, exact);
            held(beside_zeros<double, 255>(drawn), "double", 255, exact);
        }
    }

    // Beside three zeros of the circle, where the taps' sum is roundings alone, the delay is the zeros'
    // limit and no quotient of roundings: (1 - z)^3 times 10 - 9 z is 3 / 2 frames and -9 at DC, and times
    // 59 - 60 z it is 3 / 2 and 60. The frequencies are where a sum of roundings had passed for the taps'.
    // @relation(CAT-RESPONSE-014, CAT-RESPONSE-020, scope=function)
    TEST(response_fir, BesideThreeZerosNoRoundingIsReadAsTheSum) {
        const auto shallow = design_of<double, 5>({10, -39, 57, -37, 9});
        const auto steep   = design_of<double, 5>({59, -237, 357, -239, 60});
        EXPECT_NEAR(group_delay_at(shallow, -5.0483563150341266e-15), -7.5, 0.01);
        EXPECT_NEAR(group_delay_at(steep, -3.0902954324888809e-14), 61.5, 0.01);
        EXPECT_NEAR(group_delay_at(steep, -3.1695674630568792e-14), 61.5, 0.01);

        const auto brief = design_of<float, 5>({10, -39, 57, -37, 9});
        EXPECT_NEAR(group_delay_at(brief, -2.6524671739025507e-06F), -7.5F, 0.01F);
        EXPECT_NEAR(group_delay_at(brief, -5.2360041991050821e-06F), -7.5F, 0.01F);
    }

    // A limit: of more than seven zeros together the delay is not a number on them, where no sum read is
    // known: (1 - z)^8 (2 + z) at DC. One zero fewer has its limit, 7 / 2 + 1 / 3.
    // @relation(CAT-RESPONSE-020, scope=function)
    TYPED_TEST(response_fir_readings, MoreThanSevenZerosTogetherAreNotRead) {
        using real       = TypeParam;
        const auto eight = design_of<real, 10>({2, -15, 48, -84, 84, -42, 0, 12, -6, 1});
        const auto seven = design_of<real, 9>({2, -13, 35, -49, 35, -7, -7, 5, -1});
        EXPECT_TRUE(std::isnan(group_delay_at(eight, real{0})));
        EXPECT_EQ(response_at(eight, real{0}).re, real{0});
        EXPECT_NEAR(static_cast<double>(group_delay_at(seven, real{0})), 3.5 + 1.0 / 3.0, 1e-6);
    }

    /// An FFT FIR's design of `taps`, and what it is made in.
    template <typename S, std::size_t Taps, std::size_t Hop>
    struct spectrum {
        using design = catenae::fft_fir_design<S, Taps, Hop, fir_phase::any>;
        typename design::table_type                         table;
        std::array<complex<double>, design::workspace_size> workspace;
    };

    /// The worst reading of an FFT FIR at bins, beside them and between them, of either sign, against
    /// its taps' sum: over the taps' magnitudes added.
    template <typename S, typename R, std::size_t Taps, std::size_t Hop>
    wide read_spectrum(shape kind, int points) {
        static spectrum<S, Taps, Hop>                                                           made;
        static std::array<typename fir_design<S, Taps, fir_phase::any>::coefficient_type, Taps> taps;
        taps = taps_of<S, Taps>(kind, 11);
        const auto design =
            spectrum<S, Taps, Hop>::design::from_taps(design_of<S, Taps>(taps), made.table, made.workspace);
        EXPECT_TRUE(design.has_value());
        wide worst = 0;
        for (int i = 0; i <= points && design.has_value(); ++i) {
            double at = 0.5 * i / points;
            if (i % 4 == 0) {
                at = std::round(at * 2.0 * static_cast<double>(Hop)) / (2.0 * static_cast<double>(Hop));
            }
            else if (i % 4 == 3) { // between DC and its neighbour, where the last bin is most of a cycle away
                at = at / static_cast<double>(Hop);
            }
            const auto       f    = static_cast<R>(i % 4 == 1 ? at - 1e-6 : (i % 4 == 2 ? -at : at));
            const tap_sums   want = sums_of<S>(taps.data(), Taps, static_cast<wide>(f));
            const complex<R> got  = response_at(*design, f);
            worst =
                std::fmax(worst, std::abs(wide_complex(static_cast<wide>(got.re), static_cast<wide>(got.im)) - want.h)
                                     / want.sizes);
        }
        return worst;
    }

    // An FFT FIR's design reads as the taps it was made of at every frequency, at its bins and
    // between them: to the rounding of its bins, in the type it is read in.
    // @relation(CAT-RESPONSE-015, scope=function)
    TEST(response_fft_fir, ASpectrumReadsAsItsTapsAtAnyFrequency) {
#if defined(CATENAE_TEST_EMULATED)
        const int points = 12;
#else
        const int points = 120;
#endif
        // The worst of each shape's.
        const auto worst = [points](auto read) {
            wide most = 0;
            for (const shape kind : k_shapes) {
                most = std::fmax(most, read(kind, points));
            }
            return most;
        };
        const wide brief  = worst(read_spectrum<float, float, 65, 64>);
        const wide exact  = worst(read_spectrum<double, double, 65, 64>);
        const wide words  = worst(read_spectrum<q31, float, 65, 64>);
        const wide wider  = worst(read_spectrum<q4_27, double, 65, 64>);
        const wide extent = worst(read_spectrum<float, float, 513, 512>);
        const wide whole  = worst(read_spectrum<double, double, 513, 512>);
        std::printf("an FFT FIR's reading over its taps' sum: float %.3Lg, double %.3Lg, q31 in float %.3Lg, Q4.27 in "
                    "double %.3Lg; 513 taps in float %.3Lg and in double %.3Lg\n",
                    brief, exact, words, wider, extent, whole);
        EXPECT_LT(brief, 1e-6L);
        EXPECT_LT(exact, against_wide(2e-15L, 1e-14L));
        EXPECT_LT(words, 1e-6L);
        EXPECT_LT(wider, 1e-8L);
        EXPECT_LT(extent, 1e-6L);
        EXPECT_LT(whole, against_wide(2e-15L, 1e-13L));
#if !defined(CATENAE_TEST_EMULATED)
        const wide most = worst(read_spectrum<float, float, 4097, 4096>);
        const wide far  = worst(read_spectrum<double, double, 4097, 4096>);
        std::printf("4,097 taps in float %.3Lg and in double %.3Lg\n", most, far);
        EXPECT_LT(most, 1e-6L);
        EXPECT_LT(far, against_wide(2e-15L, 3e-13L));
#endif
    }

    // At a bin the reading is that bin's word, no other entering; a frequency is folded and one that is
    // not finite is not read, as every design's.
    // @relation(CAT-RESPONSE-015, CAT-RESPONSE-004, CAT-RESPONSE-005, scope=function)
    TEST(response_fft_fir, AtABinItReadsTheBin) {
        constexpr std::size_t hop = 16;
        using design              = catenae::fft_fir_design<float, 17, hop, fir_phase::any>;
        std::array<complex<float>, hop + 1> bins{};
        for (std::size_t k = 0; k <= hop; ++k) {
            const auto n = static_cast<float>(k);
            bins[k]      = {0.01f * n - 0.05f, k == 0 || k == hop ? 0.0f : 0.02f * n};
        }
        const auto read = design::from_table(catenae::table_view<complex<float>, hop + 1>(bins), {8.0f, 8.0f});
        for (std::size_t k = 0; k <= hop; ++k) {
            const float          f = static_cast<float>(k) / 32.0f;
            const complex<float> h = response_at(read, f);
            EXPECT_NEAR(h.re, bins[k].re * 16.0f, 2e-6f) << k; // the bins are the spectrum times 2 / 32
            EXPECT_NEAR(h.im, bins[k].im * 16.0f, 2e-6f) << k;
            EXPECT_EQ(response_at(read, f + 1.0f).re, h.re);
            EXPECT_EQ(response_at(read, -f).im, -h.im);
        }
        EXPECT_TRUE(std::isnan(response_at(read, std::numeric_limits<float>::infinity()).re));
        EXPECT_TRUE(std::isnan(response_at(read, std::numeric_limits<double>::quiet_NaN()).im));
    }

} // namespace
