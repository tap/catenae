// Copyright 2026 Timothy Place and the catenae contributors
//
// SampleRateTap's asynchronous converter in the scenario C8's battery measures its own with
// (tests/test_async_quality.h): a 997 Hz sine at half of full scale pushed a frame at a time at
// 48 kHz (1 + 200e-6), pulled a frame at a time at 48 kHz, for 40 s; the last second's SNR after a
// tracked sine fit (tests/support/async_sine_fit.h, shared), and the estimate at the end. Its
// float, Q15 and Q31 converters at the four profiles. catenae's comparison with SampleRateTap is
// to a tolerance (PLAN.md section 12): its servo is rewritten in float, its float path accumulates
// in float. Built and run out of tree, as tools/reference/srt_async_fingerprints.cpp is:
//
//   g++-13 -std=c++20 -O2 -ffp-contract=off -I SampleRateTap/async/include
//          -I dsptap-4b30a02/include -I tests/support tools/reference/srt_async_quality.cpp -o quality
//   ./quality > tests/support/async_converter_reference.h
//   clang-format -i tests/support/async_converter_reference.h   (the pinned version)
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <type_traits>
#include <vector>

#include "async_sine_fit.h"
#include "tap/sr/async/converter.h"

namespace {

    namespace as = tap::sr::async;
    namespace af = catenae_test::async_fit;

    constexpr double      k_rate     = 48000.0;
    constexpr double      k_tone     = 997.0;
    constexpr double      k_ppm      = 200.0;
    constexpr std::size_t k_seconds  = 40;
    constexpr std::size_t k_analysed = 48000;

    template <typename V>
    V input(std::size_t k) {
        const double x = 0.5 * std::sin(2.0 * af::pi * k_tone * static_cast<double>(k) / k_rate);
        if constexpr (std::is_floating_point_v<V>) {
            return static_cast<V>(x);
        }
        else {
            return static_cast<V>(std::lround(x * std::ldexp(1.0, 8 * static_cast<int>(sizeof(V)) - 1)));
        }
    }

    struct measured {
        double snr_db;
        double ppm;
    };

    template <typename V>
    measured run(const as::filter_spec& spec) {
        as::config cfg;
        cfg.filter = spec;
        as::basic_converter<V, 1> c(cfg);
        const double full = std::is_floating_point_v<V> ? 1.0 : std::ldexp(1.0, 8 * static_cast<int>(sizeof(V)) - 1);
        std::vector<double> kept;
        const double        in_rate = k_rate * (1.0 + k_ppm * 1e-6);
        const std::size_t   total   = k_seconds * static_cast<std::size_t>(k_rate);
        double              t_in = 0.0, t_out = 0.0;
        std::size_t         k = 0, frames_out = 0;
        while (frames_out < total) {
            if (t_in <= t_out) {
                const V x = input<V>(k++);
                static_cast<void>(c.push(&x, 1));
                t_in += 1.0 / in_rate;
                continue;
            }
            V y{};
            static_cast<void>(c.pull(&y, 1));
            t_out += 1.0 / k_rate;
            if (++frames_out > total - k_analysed) {
                kept.push_back(static_cast<double>(y) / full);
            }
        }
        if (c.status().underruns != 0) {
            std::fprintf(stderr, "underruns\n");
        }
        const af::sine_fit fit = af::fit_sine_tracked(kept, k_tone * (1.0 + k_ppm * 1e-6) / k_rate);
        return {af::snr_db(fit), c.status().ppm};
    }

} // namespace

int main() {
    const as::filter_spec specs[4] = {as::filter_spec::fast(), as::filter_spec::balanced(), as::filter_spec::program(),
                                      as::filter_spec::transparent()};
    const char* const     names[4] = {"fast", "balanced", "program", "transparent"};
    std::printf(R"(/// @file async_converter_reference.h
/// @brief SampleRateTap's asynchronous converter at 4496888 in the scenario of
/// tests/test_async_quality.h: written by tools/reference/srt_async_quality.cpp, never edited by
/// hand.
// Copyright 2026 Timothy Place and the catenae contributors
#ifndef CATENAE_TESTS_SUPPORT_ASYNC_CONVERTER_REFERENCE_H
#define CATENAE_TESTS_SUPPORT_ASYNC_CONVERTER_REFERENCE_H

namespace catenae_test {
    namespace async_reference {

        /// One profile's converter: its SNR in dB and its estimate at the end, in ppm.
        struct converter_row {
            double float_snr_db;
            double q15_snr_db;
            double q31_snr_db;
            double float_ppm;
        };

        /// fast, balanced, program, transparent.
        inline constexpr converter_row k_converters[4] = {
)");
    for (std::size_t i = 0; i < 4; ++i) {
        const measured f = run<float>(specs[i]);
        const measured a = run<std::int16_t>(specs[i]);
        const measured b = run<std::int32_t>(specs[i]);
        std::printf("            {%.2f, %.2f, %.2f, %.3f}, // %s\n", f.snr_db, a.snr_db, b.snr_db, f.ppm, names[i]);
    }
    std::printf(R"(        };

    } // namespace async_reference
} // namespace catenae_test

#endif // CATENAE_TESTS_SUPPORT_ASYNC_CONVERTER_REFERENCE_H
)");
    return 0;
}
