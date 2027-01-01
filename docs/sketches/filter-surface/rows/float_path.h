// Copyright 2026 Timothy Place
//
// float_path.h: what a float path of biquad's rows would be, a prototype kept beside the library and not in
// it. The rows are float words, taken as the stage holds them; every step is in float:
//
//   the words are finite, each pole inside the circle and its corner inside the format's range, by the
//   signs of 1 + a1 + a2, 1 - a1 + a2 and 1 - a2 (the library's response_sum3, in float);
//   the latency by the library's own scan in float (src/latency_scan.h, which svf's float designer runs);
//   the two tails by the double path's search with every double a float (float_tail.h, written by
//   float_tail.py), the exact one the larger of it and the slowest pole's decay;
//   the residue by the double path's bound, its arithmetic in float.
//
// The design is then biquad_design<float, K>::from_table() of the words and those numbers.
#ifndef SKETCH_FLOAT_PATH_H
#define SKETCH_FLOAT_PATH_H

#include <cmath>
#include <limits>

#include "catenae/biquad_design.h"
#include "float_tail.h"
#include "latency_scan.h"

namespace floated {
using namespace catenae;
using namespace catenae::detail;

inline bool finite(float x) {
    return x <= std::numeric_limits<float>::max() && x >= -std::numeric_limits<float>::max();
}

inline bool none(float x) {
    return !(x > 0.0f || x < 0.0f);
}

// The double path's bound of the sum of an impulse response's magnitudes, in float.
inline float impulse_sum_bound(float c0, float c1, float c2, float a1, float a2) {
    const float d1 = c1 - c0 * a1, d2 = c2 - c0 * a2, half = -0.5f * a1, disc = half * half - a2;
    float       mp = 0.0f, mq = 0.0f, modes = std::numeric_limits<float>::infinity();
    if (disc < 0.0f) {
        const float im = std::sqrt(-disc);
        mp = mq = std::sqrt(a2);
        modes   = std::hypot(d1 * half + d2, d1 * im) / (im * (1.0f - mp));
    }
    else {
        const float r = std::sqrt(disc);
        mp            = std::fabs(half + r);
        mq            = std::fabs(half - r);
        if (r > 0.0f)
            modes = std::fabs((d1 * (half + r) + d2) / (2.0f * r)) / (1.0f - mp) + std::fabs((d1 * (half - r) + d2) / (2.0f * r)) / (1.0f - mq);
    }
    const float both = (std::fabs(d1) + std::fabs(d2)) / ((1.0f - mp) * (1.0f - mq));
    return std::fabs(c0) + (modes < both ? modes : both);
}

// 1 less the largest pole radius of a row, without the subtraction.
inline float pole_margin(const biquad_row<float>& c) {
    const float a1 = c[3], a2 = c[4];
    if (none(a1) && none(a2)) return 1.0f;
    const float disc = 0.25f * a1 * a1 - a2;
    if (disc < 0.0f) return -std::expm1(0.5f * std::log1p(a2 - 1.0f));
    const float root = 2.0f * std::sqrt(disc);
    const float up   = 2.0f * detail::response_sum3(1.0f, a1, a2) / ((2.0f + a1) + root);
    const float down = 2.0f * detail::response_sum3(1.0f, -a1, a2) / ((2.0f - a1) + root);
    const float least = up < down ? up : down;
    return least < 1.0f ? least : 1.0f;
}

// The design of float rows, or a status. `stated`, where given, is the latency and nothing is scanned.
template <std::size_t K>
__attribute__((noinline)) expected<biquad_design<float, K>, status> from_rows(const std::array<biquad_row<float>, K>& rows, float reference, bool everywhere,
                                                                               const stage_latency* stated = nullptr) {
    constexpr float k_low = 3.1415927e-4f * 0.9990234375f; // tan(pi 1e-4), a part in 1,024 under
    std::array<detail::s_section<float>, K> sections{};
    float least = 1.0f, low = std::numeric_limits<float>::infinity(), high = 0.0f, held = 0.0f;
    for (std::size_t s = 0; s < K; ++s) {
        const biquad_row<float>& c = rows[s];
        for (float w : c)
            if (!finite(w)) return unexpected(status::invalid_argument);
        const float d0 = detail::response_sum3(1.0f, c[3], c[4]), d2 = detail::response_sum3(1.0f, -c[3], c[4]);
        if (!(d0 > 0.0f && d2 > 0.0f && c[4] < 1.0f)) return unexpected(status::out_of_range);
        if (!(none(c[3]) && none(c[4]))) {
            const float corner = std::sqrt(d0 / d2);
            low                = corner < low ? corner : low;
            high               = corner > high ? corner : high;
        }
        const float margin = pole_margin(c);
        least              = margin < least ? margin : least;
        sections[s]        = detail::section_of<float>(c);
        held               = held * impulse_sum_bound(c[0], c[1], c[2], c[3], c[4]) + 9.0f * impulse_sum_bound(1.0f, 0.0f, 0.0f, c[3], c[4]);
    }
    if (!finite(reference)) return unexpected(status::invalid_argument);
    if (reference < 0.0f || reference > 0.5f || !(low >= k_low && high * k_low <= 1.0f)) return unexpected(status::out_of_range);
    stage_latency latency{};
    if (stated != nullptr) {
        latency = *stated;
    }
    else {
        bool passes = true;
        latency     = detail::scanned_latency_above<float>(span<const detail::s_section<float>>(sections.data(), K), detail::response_point_of(reference),
                                                           everywhere ? detail::k_rows_floor<float> : 0.4921875f, passes);
    }
    if (!finite(latency.nominal) || !finite(latency.deviation)) return unexpected(status::out_of_range);
    std::size_t exact = floated_tail::exact_tail_frames<float, K>(rows);
    if (least < 1.0f) {
        const float nepers = 0.6931472f * static_cast<float>(std::numeric_limits<float>::max_exponent - std::numeric_limits<float>::min_exponent + 1);
        const float frames = nepers / -std::log1p(-least);
        const std::size_t pole = frames < 4.0e9f ? static_cast<std::size_t>(frames) + 1 : std::numeric_limits<std::size_t>::max();
        exact = pole > exact ? pole : exact;
    }
    const float f = (held > 256.0f ? held : 256.0f) * std::numeric_limits<float>::min();
    return biquad_design<float, K>::from_table(rows, biquad_numbers{latency.nominal, latency.deviation, exact, floated_tail::practical_tail_frames<K>(rows),
                                                                    f > 0.0f ? f : std::numeric_limits<float>::denorm_min()});
}
} // namespace floated

#endif
