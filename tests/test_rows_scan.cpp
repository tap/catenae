/// @file test_rows_scan.cpp
/// @brief The deviation a caller's own sections state (src/rows_scan.h), beside a dense search of the
/// designs that state it.
//
// Copyright 2026 Timothy Place

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <vector>

#include <gtest/gtest.h>

#include "catenae/biquad_design.h"
#include "catenae/biquad_rows.h"
#include "catenae/latency_band.h"
#include "catenae/response.h"
#include "catenae/svf_design.h"
#include "rows_support.h"

namespace {

    using catenae::biquad_design;
    using catenae::biquad_response;
    using catenae::biquad_rows;
    using catenae::biquad_spec;
    using catenae::latency_band;
    using catenae::q31;
    using rows_support::dense_deviation;
    using rows_support::k_pi;

    /// Tangents 48 to the octave, and 100 either side of each corner over four of its widths.
    template <std::size_t K>
    std::vector<double> tangents_about(const std::array<biquad_spec, K>& specs) {
        std::vector<double> xs = rows_support::octave_tangents(48);
        for (const biquad_spec& s : specs) {
            const double root = std::sqrt(std::pow(10.0, std::fabs(s.gain_db) / 40.0));
            const double x0   = std::tan(k_pi * s.frequency);
            for (int a = -100; a <= 100; ++a) {
                xs.push_back(x0 * std::exp(std::fmin(1.0, root / s.q) * a / 25.0));
            }
        }
        return xs;
    }

    template <std::size_t K>
    biquad_rows<K> rows_of(const std::array<biquad_spec, K>& specs, latency_band band, double reference) {
        biquad_rows<K> rows{};
        for (std::size_t k = 0; k < K; ++k) {
            rows.rows[k] = biquad_design<double>::from_spec(specs[k])->table()[0];
        }
        rows.band                = band;
        rows.reference_frequency = reference;
        return rows;
    }

    template <std::size_t K>
    double against_dense(const std::array<biquad_spec, K>& specs, latency_band band, double reference) {
        const auto design = biquad_design<double, K>::from_rows(rows_of(specs, band, reference));
        EXPECT_TRUE(design.has_value());
        const double dense =
            dense_deviation(*design, catenae::group_delay_at(*design, reference),
                            band == latency_band::everywhere ? 1e-12 : 0.4921875, tangents_about(specs));
        return static_cast<double>(design->latency().deviation) / dense;
    }

    // Two sections whose largest departure is on the narrower's flank, between two of the points.
    // @relation(CAT-ROWS-SCAN-002, scope=function)
    TEST(rows_scan, ACascadeIsSearchedBetweenThePoints) {
        const std::array<biquad_spec, 2> specs{{{biquad_response::peaking, 0.0112575434, 17.093, -6.1745},
                                                {biquad_response::peaking, 0.470291901, 0.847239, -8.7766}}};
        for (const latency_band band : {latency_band::passband, latency_band::everywhere}) {
            const double ratio = against_dense(specs, band, 0.0);
            EXPECT_GT(ratio, 0.999);
            EXPECT_LT(ratio, 1.001);
        }
        const auto design = biquad_design<double, 2>::from_rows(rows_of(specs, latency_band::passband, 0.0));
        ASSERT_TRUE(design.has_value());
        EXPECT_NEAR(design->latency().deviation, 41.5707f, 1e-3f);
    }

    // The largest departure stands beside a point that is nine tenths of the largest the points read.
    // @relation(CAT-ROWS-SCAN-002, scope=function)
    TEST(rows_scan, AFlankUnderTheLargestPointIsSearchedToo) {
        const std::array<biquad_spec, 3> specs{{{biquad_response::peaking, 0.0576647, 6.13083, -5.78055},
                                                {biquad_response::peaking, 0.0190796, 19.0844, -5.98747},
                                                {biquad_response::peaking, 0.0150277, 3.60864, -3.38674}}};
        const auto design = biquad_design<double, 3>::from_rows(rows_of(specs, latency_band::passband, 0.0));
        ASSERT_TRUE(design.has_value());
        EXPECT_NEAR(design->latency().deviation, 28.2501f, 1e-3f); // 25.468 where it is not
        EXPECT_GT(against_dense(specs, latency_band::passband, 0.0), 0.999);
    }

    // @relation(CAT-ROWS-SCAN-001, CAT-ROWS-SCAN-003, scope=function)
    TEST(rows_scan, ACascadesDeviationIsWithinAThirtySecondOfADenseSearch) {
        rows_support::words w(77);
        double              least = 1.0;
        for (int i = 0; i < rows_support::draws(60); ++i) {
            std::array<biquad_spec, 3> specs{};
            for (biquad_spec& s : specs) {
                s = {biquad_response::peaking, 0.002 * std::pow(200.0, w.unit()), std::pow(10.0, w.between(-0.5, 1.5)),
                     w.between(-15.0, 15.0)};
            }
            const double ratio = against_dense(specs, i % 2 == 0 ? latency_band::passband : latency_band::everywhere,
                                               i % 3 == 0 ? 0.0 : w.between(0.0, 0.5));
            least              = std::min(least, ratio);
        }
        std::printf("the least deviation of %d cascades: %.4f of a dense search's\n", rows_support::draws(60), least);
        EXPECT_GT(least, 1.0 / 1.04);
    }

    // The zeros of a q31 notch's and a low-pass's words stand off the circle, where the delay is as large as it
    // likes; read everywhere, their deviation is the exact design's.
    // @relation(CAT-ROWS-SCAN-001, scope=function)
    TEST(rows_scan, AZeroTheWordsLeftBesideTheCircleIsNotRead) {
        for (const biquad_response response : {biquad_response::lowpass, biquad_response::notch}) {
            for (const double f : {0.003, 0.05, 0.13, 0.31}) {
                const auto exact = biquad_design<double>::from_spec({response, f, 1.5});
                const auto held  = biquad_design<q31>::from_rows({exact->table()});
                const auto truth = biquad_design<double>::from_rows({exact->table()});
                ASSERT_TRUE(held.has_value() && truth.has_value());
                EXPECT_LT(static_cast<double>(held->latency().deviation),
                          1.05 * static_cast<double>(truth->latency().deviation))
                    << f;
            }
        }
    }

    // The words of a q31 high-pass at the lowest corners part its two zeros, and a floor of 1e-14 of the largest power
    // reads what stands beside them, up to ten times the filter's own deviation; the millionth of the gain reads 1.86
    // times at most.
    // @relation(CAT-ROWS-SCAN-001, scope=function)
    TEST(rows_scan, TheFloorIsAMillionthOfTheGain) {
        for (int i = 0; i < 30; ++i) {
            const double q     = 0.3 + 0.03 * i;
            const auto   exact = biquad_design<double>::from_spec({biquad_response::highpass, 1.2e-4, q});
            const auto   held  = biquad_design<q31>::from_rows({exact->table(), 1.2e-4});
            const auto   truth = biquad_design<double>::from_rows({exact->table(), 1.2e-4});
            ASSERT_TRUE(held.has_value() && truth.has_value());
            EXPECT_LT(held->latency().deviation, 2.0f * truth->latency().deviation) << q;
            EXPECT_GT(held->latency().deviation, 0.95f * truth->latency().deviation) << q;
        }
    }

    // A limit: of poles a part in ten million from the circle the points, held in float, stand too far apart, and
    // one section's deviation is a part of the largest. A cascade's is searched.
    // @relation(CAT-ROWS-SCAN-003, scope=function)
    TEST(rows_scan, NearTheCircleOneSectionsDeviationIsShort) {
        // A q15 row whose poles are 1.7e-8 from the circle, at a tangent of 0.96.
        const std::array<double, 5> near{0.18858096096664667, 0.017082808539271355, 0.18858096655458212,
                                         0.090586070902645588, 0.99999996647238731};
        const auto                  design = biquad_design<catenae::q15>::from_rows({{{near}}});
        ASSERT_TRUE(design.has_value());
        const double        corner = std::acos(-0.5 * near[3] / std::sqrt(near[4])) / (2.0 * k_pi);
        const double        width  = 0.5 * (1.0 - near[4]) / (2.0 * k_pi);
        const double        about  = catenae::group_delay_at(*design, 0.0);
        std::vector<double> xs;
        for (int a = -400; a <= 400; ++a) {
            xs.push_back(std::tan(k_pi * (corner + width * a / 50.0)));
        }
        const double ratio =
            static_cast<double>(design->latency().deviation) / dense_deviation(*design, about, 1e-12, xs);
        std::printf("a q15 row whose poles are 1.7e-8 from the circle: %.4f of a dense search's\n", ratio);
        EXPECT_LT(ratio, 0.5);
        EXPECT_GT(ratio, 0.01);

        // Two sections as near are searched, as many steps as the narrower asks for.
        const std::array<std::array<double, 5>, 2> pair{
            {{5.3085386753082275e-08, 0.0, 0.0, -0.63134225644171238, 0.99999994412064552},
             {0.1051830193027854, -0.028013037517666817, 0.11769520305097103, -0.25177226960659027,
              0.99999947845935822}}};
        const auto two = biquad_design<q31, 2>::from_rows({pair, 0.0, latency_band::passband});
        ASSERT_TRUE(two.has_value());
        std::vector<double> ys;
        for (const std::array<double, 5>& row : pair) {
            const double angle = std::acos(-0.5 * row[3] / std::sqrt(row[4]));
            const double reach = 0.5 * (1.0 - row[4]);
            for (int a = -400; a <= 400; ++a) {
                ys.push_back(std::tan(0.5 * (angle + reach * a / 100.0)));
            }
        }
        EXPECT_GT(static_cast<double>(two->latency().deviation)
                      / dense_deviation(*two, catenae::group_delay_at(*two, 0.0), 0.4921875, ys),
                  0.96);
    }

    // A limit: one section is read at the points, and a pair of zeros off its poles turns the delay between them.
    // @relation(CAT-ROWS-SCAN-003, scope=function)
    TEST(rows_scan, OneSectionIsReadAtThePoints) {
        rows_support::words w(5);
        double              least = 1.0;
        for (int i = 0; i < rows_support::draws(400); ++i) {
            const double pole  = 2.0 * k_pi * 0.002 * std::pow(200.0, w.unit());
            const double q     = std::pow(10.0, w.between(-0.5, 1.5));
            const double zero  = std::fmin(3.1, pole * std::exp(w.between(-1.5, 1.5) / q));
            const double alpha = 0.5 * std::sin(pole) / q;
            const double beta = 0.5 * std::sin(zero) / std::pow(10.0, w.between(-0.5, 2.0)) * (i % 2 == 0 ? 1.0 : -1.0);
            const biquad_rows<1> rows{
                {{{(1.0 + beta) / (1.0 + alpha), -2.0 * std::cos(zero) / (1.0 + alpha), (1.0 - beta) / (1.0 + alpha),
                   -2.0 * std::cos(pole) / (1.0 + alpha), (1.0 - alpha) / (1.0 + alpha)}}}};
            const auto design = biquad_design<double>::from_rows(rows);
            ASSERT_TRUE(design.has_value());
            std::vector<double> xs = rows_support::octave_tangents(48);
            for (int a = -100; a <= 100; ++a) {
                xs.push_back(std::tan(0.5 * pole) * std::exp(std::fmin(1.0, 1.0 / q) * a / 25.0));
                xs.push_back(std::tan(0.5 * zero) * std::exp(std::fmin(1.0, beta) * a / 25.0));
            }
            const double dense = dense_deviation(*design, catenae::group_delay_at(*design, 0.0), 1e-12, xs);
            least              = std::min(least, static_cast<double>(design->latency().deviation) / dense);
        }
        std::printf("the least deviation of %d single sections: %.4f of a dense search's\n", rows_support::draws(400),
                    least);
        EXPECT_GT(least, 0.85);
        EXPECT_LT(least, 0.995);
    }

    // A limit: a second resonance whose top is the band's floor is in the band or out of it by a part in 1e5 of its
    // gain.
    // @relation(CAT-ROWS-SCAN-004, scope=function)
    TEST(rows_scan, AResonanceAtTheFloorIsATie) {
        const auto deviation_at = [](double gain_db) {
            const std::array<biquad_spec, 2> specs{
                {{biquad_response::peaking, 0.2, 1.0, 10.0}, {biquad_response::peaking, 0.02, 20.0, gain_db}}};
            const auto design = biquad_design<double, 2>::from_rows(rows_of(specs, latency_band::passband, 0.0));
            EXPECT_TRUE(design.has_value());
            return static_cast<double>(design->latency().deviation);
        };
        // The gain at which the second top is 3.08 dB under the first, by bisection of what the scan states.
        double low  = 5.0;
        double high = 8.0;
        ASSERT_GT(deviation_at(high), 4.0);
        for (int i = 0; i < 40; ++i) {
            const double middle                                            = 0.5 * (low + high);
            (deviation_at(middle) > 0.9 * deviation_at(high) ? high : low) = middle;
        }
        std::printf("a second peak of %.6f dB is read to depart %.3f frames, and of %.6f dB %.3f\n", low,
                    deviation_at(low), high, deviation_at(high));
        EXPECT_LT(high - low, 1e-9);
        EXPECT_GT(std::fabs(deviation_at(high) - deviation_at(low)), 0.05 * deviation_at(high));
    }

} // namespace
