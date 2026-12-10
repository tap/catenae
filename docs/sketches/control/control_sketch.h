/// @file control_sketch.h
/// The skeleton docs/design/control.md is measured on: a frequency control to the filter's `g`,
/// octaves to a frequency, and the state-variable filter driven by a control, over the library's
/// own kernel. Throwaway: nothing in the library is built from it, and it reads `catenae/detail/`,
/// which a sketch may.
//
// Copyright 2026 Timothy Place
#ifndef CATENAE_SKETCH_CONTROL_SKETCH_H
#define CATENAE_SKETCH_CONTROL_SKETCH_H

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <limits>
#include <type_traits>

#include "catenae/detail/log_domain.h"
#include "catenae/detail/shift.h"
#include "catenae/detail/svf_kernel.h"
#include "catenae/sample_format.h"
#include "control_tables.h"

namespace sketch {

namespace cd = catenae::detail;


// --- A frequency, c = 2 f / fs, to g = tan(pi c / 2) -----------------------------------------------

/// The designer's way in T: tan(pi f) at f = c / 2, by its reciprocal above a quarter of the rate.
template <typename T>
inline T tan_g(T c) noexcept {
    constexpr T half_pi = static_cast<T>(1.5707963267948966);
    if (c <= T(0.5)) {
        return std::tan(half_pi * c);
    }
    return T{1} / std::tan(half_pi * (T{1} - c));
}

/// The fit in float: c R(c^2) / ((1 - c) (1 + c)), R of degree 5 by Horner; one division.
constexpr float fit_g(float c) noexcept {
    const float u   = c * c;
    float       acc = static_cast<float>(k_tan_quotient[5]);
    for (std::size_t i = 5; i-- > 0;) {
        acc = static_cast<float>(k_tan_quotient[i]) + acc * u;
    }
    return (c * acc) / ((1.0f - c) * (1.0f + c));
}

/// The same in double, R of a degree double is worth.
template <std::size_t N>
constexpr double fit_g(double c, const std::array<double, N>& r) noexcept {
    const double u   = c * c;
    double       acc = r[N - 1];
    for (std::size_t i = N - 1; i-- > 0;) {
        acc = r[i] + acc * u;
    }
    return (c * acc) / ((1.0 - c) * (1.0 + c));
}

constexpr double fit_g(double c) noexcept {
    return fit_g(c, k_tan_quotient_f64);
}

/// The fit in integers: g in Q5.26 of c in q31, from 2^15 to 0.98: u = c^2 in Q0.32, R by Horner
/// in Q2.30 with each product floored, and one division of 64 bits by 32, rounded to the nearest.
/// Below 2^15 the divisor would be 0 and above 0.98 the quotient passes its word: the stage's
/// clamp keeps c inside (design 6.3).
constexpr std::int32_t fit_g_q26(std::int32_t c) noexcept {
    const auto          wide = static_cast<std::uint64_t>(c);
    const auto          u    = static_cast<std::uint32_t>((wide * wide) >> 30u);
    const std::int32_t  r    = cd::horner_q2_30(k_tan_quotient_q30, static_cast<std::int64_t>(u));
    const std::uint64_t n    = (wide * static_cast<std::uint64_t>(r)) >> 3u;
    const std::uint32_t d    = 0u - u; // 2^32 - u
    return static_cast<std::int32_t>((n + (d >> 1u)) / d);
}

/// The fit as it was audited, its quotient floored.
constexpr std::int32_t fit_g_q26_floored(std::int32_t c) noexcept {
    const auto          wide = static_cast<std::uint64_t>(c);
    const auto          u    = static_cast<std::uint32_t>((wide * wide) >> 30u);
    const std::int32_t  r    = cd::horner_q2_30(k_tan_quotient_q30, static_cast<std::int64_t>(u));
    const std::uint64_t n    = (wide * static_cast<std::uint64_t>(r)) >> 3u;
    const std::uint32_t d    = 0u - u;
    return static_cast<std::int32_t>(n / d);
}


// --- Octaves below Nyquist, o = log2 c, to c ------------------------------------------------------

/// c in q31 of o in Q7.24: the log domain's exp2, its mantissa rounded once. The largest word at
/// o >= 0, and 0 where the result is below half a step.
constexpr std::int32_t octaves_q31(std::int32_t o) noexcept {
    if (o >= 0) {
        return std::numeric_limits<std::int32_t>::max();
    }
    const std::int32_t n    = cd::shift_right(o, 24);
    const std::int64_t f    = static_cast<std::int64_t>(o - cd::shift_left(n, 24)) * 256;
    const std::int32_t r    = cd::horner_q2_30(cd::k_exp2_quotient, f);
    const std::int64_t mant = cd::shift_left(std::int64_t{1}, 30) + cd::shift_right(static_cast<std::int64_t>(r) * f, 32);
    const int          s    = -n - 1;
    if (s > 31) {
        return 0;
    }
    if (s == 0) {
        return static_cast<std::int32_t>(mant);
    }
    return static_cast<std::int32_t>(cd::shift_right(mant + cd::shift_left(std::int64_t{1}, s - 1), s));
}

/// c of o in float by the same quotient: the whole part of o as the float's exponent. An o that
/// is not a number gives it back; an o at or above 0 gives 1; one below -126 gives 0, so no result
/// is subnormal.
inline float octaves_fit(float o) noexcept {
    if (!(o < 0.0f)) {
        return o != o ? o : 1.0f;
    }
    if (o < -126.0f) {
        return 0.0f;
    }
    const auto  whole = static_cast<std::int32_t>(o);
    const auto  n     = whole - (o < static_cast<float>(whole) ? 1 : 0);
    const float f     = o - static_cast<float>(n);
    float       acc   = static_cast<float>(cd::k_exp2_quotient[5]) * (1.0f / 1073741824.0f);
    for (std::size_t i = 5; i-- > 0;) {
        acc = static_cast<float>(cd::k_exp2_quotient[i]) * (1.0f / 1073741824.0f) + acc * f;
    }
    const std::uint32_t bits = static_cast<std::uint32_t>(n + 127) << 23u;
    float               scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return (1.0f + f * acc) * scale;
}

/// The same in double, by a quotient of double's worth; 0 below -1022.
inline double octaves_fit(double o) noexcept {
    if (!(o < 0.0)) {
        return o != o ? o : 1.0;
    }
    if (o < -1022.0) {
        return 0.0;
    }
    const auto   whole = static_cast<std::int32_t>(o);
    const auto   n     = whole - (o < static_cast<double>(whole) ? 1 : 0);
    const double f     = o - static_cast<double>(n);
    double       acc   = k_exp2_quotient_f64[k_exp2_quotient_f64.size() - 1];
    for (std::size_t i = k_exp2_quotient_f64.size() - 1; i-- > 0;) {
        acc = k_exp2_quotient_f64[i] + acc * f;
    }
    const std::uint64_t bits = static_cast<std::uint64_t>(n + 1023) << 52u;
    double              scale;
    std::memcpy(&scale, &bits, sizeof scale);
    return (1.0 + f * acc) * scale;
}

/// c of o in float by the maths library.
inline float octaves_libm(float o) noexcept {
    return o < 0.0f ? std::exp2(o) : 1.0f;
}


// --- The filter, its g a control's --------------------------------------------------------------------

/// How a frame's g is had of the control.
enum class how { tan, fit, g_itself };

/// `Sections` sections over `Ch` interleaved channels, `k` and the mixes a design's and `g` a
/// control's: what a frame derives is derived once, for every channel.
template <typename S, std::size_t Ch, std::size_t Sections>
struct controlled {
    using value_type   = catenae::storage_t<S>;
    using word_type    = cd::svf_word_t<S>;
    using row_type     = cd::svf_row<word_type>;
    using pair_type    = cd::svf_pair<word_type>;
    using state_type   = cd::svf_state_t<S>;
    using control_type = std::conditional_t<catenae::format_traits<S>::is_fixed_point, std::int32_t, value_type>;
    static constexpr bool k_fixed = catenae::format_traits<S>::is_fixed_point;

    std::array<row_type, Sections> rows;  ///< the design's: g is replaced each frame
    control_type                   low;   ///< the control's range, in its own unit, or g's where it is g
    control_type                   high;

    struct state {
        std::array<pair_type, Sections>                                 derived;
        std::array<std::uint64_t, Sections>                             divisor; ///< fixed: the frame before's
        std::array<std::array<cd::svf_pair<state_type>, Sections>, Ch> ic;
        // What a ramp of k and the mixes beside the control keeps.
        std::array<row_type, Sections>                        goal;
        std::array<cd::svf_row<cd::svf_step_t<S>>, Sections> step;
        std::uint32_t                                         remaining;
    };

    void reset(state& st) const noexcept {
        st = state{};
        for (std::size_t s = 0; s < Sections; ++s) {
            st.derived[s] = cd::svf_derived(rows[s][0], rows[s][1]);
            if constexpr (k_fixed) {
                st.divisor[s] = cd::svf_divisor(rows[s][0], rows[s][1]);
            }
            st.goal[s] = rows[s];
        }
    }

    /// A ramp of `frames` frames of k and the mixes to `to`, from the design's own.
    void ramp_to(state& st, const std::array<row_type, Sections>& to, std::uint32_t frames) const noexcept {
        for (std::size_t s = 0; s < Sections; ++s) {
            for (std::size_t j = 0; j < 5; ++j) {
                if constexpr (k_fixed) {
                    st.step[s][j] = cd::svf_ramp_step(st.goal[s][j], to[s][j], frames);
                }
                else {
                    st.step[s][j] = (to[s][j] - st.goal[s][j]) / static_cast<word_type>(frames);
                }
            }
            st.goal[s] = to[s];
        }
        st.remaining = frames;
    }

    /// g of one control value, clamped to the range; a control that is not a number is the
    /// range's lowest.
    template <how How>
    word_type g_of(control_type c) const noexcept {
        const control_type held = !(c >= low) ? low : (c > high ? high : c);
        if constexpr (How == how::g_itself) {
            return held;
        }
        else if constexpr (k_fixed) {
            return fit_g_q26(held);
        }
        else if constexpr (How == how::tan) {
            return tan_g(held);
        }
        else {
            return fit_g(held);
        }
    }

    /// a1 and a2 of a frame's g and a section's k: in fixed point the frame before's a1 where the
    /// divisor did not move, two Newton steps from it where the divisor moved by at most 2^-8 of
    /// itself, else the quotient and one.
    pair_type derive(state& st, std::size_t s, word_type g, word_type k) const noexcept {
        if constexpr (k_fixed) {
            const std::uint64_t d      = cd::svf_divisor(g, k);
            const std::uint64_t before = st.divisor[s];
            const std::uint64_t moved  = d > before ? d - before : before - d;
            const auto          seed   = static_cast<std::uint32_t>(st.derived[s][0]);
            const std::uint32_t a1 = moved == 0u               ? seed
                                     : moved <= (before >> 8u) ? cd::svf_newton(cd::svf_newton(seed, d), d)
                                                               : cd::svf_reciprocal(d);
            st.divisor[s] = d;
            return {static_cast<std::int32_t>(a1), cd::svf_a2(g, a1)};
        }
        else {
            return cd::svf_derived(g, k);
        }
    }

    /// One frame of one channel through the sections, as svf.h's.
    static value_type through(const std::array<row_type, Sections>&  rows_now,
                              const std::array<pair_type, Sections>& derived,
                              std::array<cd::svf_pair<state_type>, Sections>& ic, value_type x) noexcept {
        if constexpr (k_fixed) {
            constexpr int              below = cd::k_svf_below<S>;
            constexpr std::int64_t     most  = std::numeric_limits<value_type>::max();
            constexpr std::int64_t     least = std::numeric_limits<value_type>::min();
            constexpr std::int64_t     joint = cd::k_svf_joint_limit<state_type>;
            state_type                 v     = cd::shift_left(static_cast<state_type>(x), below);
            cd::svf_sum_t<state_type> sum{};
            for (std::size_t s = 0; s < Sections; ++s) {
                sum = cd::svf_frame(rows_now[s], derived[s], ic[s], v);
                if (s + 1 < Sections) {
                    v = static_cast<state_type>(sum.rounded(26, -joint, joint));
                }
            }
            return static_cast<value_type>(sum.rounded(26 + below, least, most));
        }
        else {
            value_type v = x;
            for (std::size_t s = 0; s < Sections; ++s) {
                v = cd::svf_frame(rows_now[s], derived[s], ic[s], v);
            }
            return v;
        }
    }

    /// `frames` frames: the control beside the audio, a value a frame.
    template <how How>
    void run(state& st, const value_type* in, const control_type* control, value_type* out,
             std::size_t frames) const noexcept {
        for (std::size_t f = 0; f < frames; ++f) {
            const word_type                g = g_of<How>(control[f]);
            std::array<row_type, Sections> now{};
            if (st.remaining > 0) {
                --st.remaining;
                for (std::size_t s = 0; s < Sections; ++s) {
                    if constexpr (k_fixed) {
                        now[s] = cd::svf_ramp_row(st.goal[s], st.step[s], st.remaining);
                    }
                    else {
                        for (std::size_t j = 0; j < 5; ++j) {
                            now[s][j] = st.goal[s][j] - st.step[s][j] * static_cast<word_type>(st.remaining);
                        }
                    }
                }
            }
            else {
                now = st.goal;
            }
            for (std::size_t s = 0; s < Sections; ++s) {
                now[s][0]     = g;
                st.derived[s] = derive(st, s, g, now[s][1]);
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                out[f * Ch + c] = through(now, st.derived, st.ic[c], in[f * Ch + c]);
            }
        }
    }

    /// The same work with the control as one more channel of the input, which is then not in
    /// place: `in` is frames of Ch + 1 values, the last the control's.
    template <how How>
    void run_extra_channel(state& st, const value_type* in, value_type* out, std::size_t frames) const noexcept {
        static_assert(!k_fixed, "a control beside fixed-point audio has its own format: no extra channel carries it");
        for (std::size_t f = 0; f < frames; ++f) {
            const word_type                g   = g_of<How>(in[f * (Ch + 1) + Ch]);
            std::array<row_type, Sections> now{};
            if (st.remaining > 0) {
                --st.remaining;
                for (std::size_t s = 0; s < Sections; ++s) {
                    if constexpr (k_fixed) {
                        now[s] = cd::svf_ramp_row(st.goal[s], st.step[s], st.remaining);
                    }
                    else {
                        for (std::size_t j = 0; j < 5; ++j) {
                            now[s][j] = st.goal[s][j] - st.step[s][j] * static_cast<word_type>(st.remaining);
                        }
                    }
                }
            }
            else {
                now = st.goal;
            }
            for (std::size_t s = 0; s < Sections; ++s) {
                now[s][0]     = g;
                st.derived[s] = derive(st, s, g, now[s][1]);
            }
            for (std::size_t c = 0; c < Ch; ++c) {
                out[f * Ch + c] = through(now, st.derived, st.ic[c], in[f * (Ch + 1) + c]);
            }
        }
    }
};

} // namespace sketch

#endif // CATENAE_SKETCH_CONTROL_SKETCH_H
