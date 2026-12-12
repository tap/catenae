/// @file howl_detector.cpp
/// @brief The howl detector's compiled core, in float and in double: its designer, its
/// coefficients at reset, its bank and its decision.
//
// Copyright 2026 Timothy Place
//
// MuTap's howl_detector.h at c6ce7a7 (NOTICE.md): its spec's checks and defaults, the bank, the ring
// of line levels, the least-squares slope, the integrated rise, the programme level and the hold,
// each in the stage's own type. Where MuTap calls the maths library on the audio path the core does
// not: a band's level in decibels is catenae's log2, and every threshold in decibels, a prominence,
// the fit's residual, the ceiling and the level over the programme, is compared as the ratio it
// stands for, which the designer computes once. The coefficients are the bilinear band-pass of
// unit peak gain (Bristow-Johnson's cookbook), computed at reset from the edges in octaves by
// `octaves_to_frequency`'s quotient and the tangent by the state-variable filter's fit, so they
// call no maths library either. The designer calls the target's library in the stage's type.

#include "catenae/howl_detector.h"

#include <cmath>
#include <cstring>

#include "catenae/detail/log_domain.h"
#include "catenae/octaves_to_frequency.h"
#include "catenae/svf_controlled_design.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        /// Added to the resonators' input: a band-pass rejects it, and it keeps the recursion's
        /// state normal in digital silence.
        template <typename T>
        constexpr T k_bias = T(1e-20);

        /// Added to every rectified band sample: the envelopes settle here in silence.
        template <typename T>
        constexpr T k_env_floor = T(1e-20);

        /// Added to a prominence's two sides.
        template <typename T>
        constexpr T k_prominence_floor = T(1e-9);

        /// Added to a hop's mean square.
        template <typename T>
        constexpr T k_power_floor = T(1e-30);

        /// 20 log10(2) over 2^24: a Q7.24 log2 in decibels of amplitude.
        template <typename T>
        constexpr T k_db_per_unit = T(6.0205999132796239042747778944899 / 16777216.0);

        /// Whether a value is finite, without the maths library.
        template <typename T>
        constexpr bool finite(T x) noexcept {
            return x <= std::numeric_limits<T>::max() && x >= -std::numeric_limits<T>::max();
        }

        /// The spec's checks, MuTap's `validated()`, and the linearity at 0 or above: the
        /// statuses of the card.
        template <typename T>
        status checked(const howl_detector_spec<T>& c, T rate, std::size_t hop) noexcept {
            if (!finite(rate) || !(rate > T(0)) || hop == 0 || hop > (std::size_t{1} << 31u)) {
                return status::invalid_argument;
            }
            if (!finite(c.f_lo_hz) || !finite(c.f_hi_hz) || !(c.f_lo_hz > T(0)) || !(c.f_hi_hz > c.f_lo_hz)
                || !(c.f_hi_hz < rate / T(2))) {
                return status::out_of_range;
            }
            for (const T t : {c.q, c.attack, c.release, c.loop_period, c.program}) {
                if (!finite(t) || !(t > T(0))) {
                    return status::out_of_range;
                }
            }
            if (!finite(c.hold) || !(c.hold >= T(0)) || !finite(c.growth_window)
                || !(c.growth_window * rate >= T(3) * static_cast<T>(hop))) {
                return status::out_of_range;
            }
            for (const T t : {c.prominence_db, c.growth_db_per_pass, c.linearity_db, c.rise_db, c.ceiling_db,
                              c.level_db, c.level_prominence_db}) {
                if (!finite(t)) {
                    return status::out_of_range;
                }
            }
            return c.linearity_db >= T(0) ? status{} : status::out_of_range;
        }

        /// Band b's coefficients of `bands`: its centre by the octaves' quotient, its tangent by
        /// the fit, and the bilinear band-pass of unit peak gain at Q.
        template <typename T>
        void band(const howl_detector_numbers<T>& n, std::size_t b, std::size_t bands, T& a1, T& a2, T& g) noexcept {
            const T t  = static_cast<T>(b) / static_cast<T>(bands - 1);
            const T o  = n.low_octaves + (n.high_octaves - n.low_octaves) * t;
            const T c  = octaves_to_frequency_value(o);
            const T k  = svf_fit_g(c);
            const T kq = k / n.q;
            const T a0 = T(1) + kq + k * k;
            g          = kq / a0;
            a1         = T(2) * (k * k - T(1)) / a0;
            a2         = (T(1) - kq + k * k) / a0;
        }

        /// MuTap's `run_bank` over `len` values `stride` apart: the hop's sum of squares.
        template <typename T>
        void bank(const howl_view<T>& v, const T* in, std::size_t len, std::size_t stride, T att, T rel) noexcept {
            T sq = v.scalars->hop_sq;
            for (std::size_t i = 0; i < len; ++i) {
                const T x  = in[i * stride];
                const T xb = x + k_bias<T>;
                sq += x * x;
                for (std::size_t b = 0; b < v.bands; ++b) {
                    const T w = xb - v.a1[b] * v.w1[b] - v.a2[b] * v.w2[b];
                    const T y = std::fabs(v.g[b] * (w - v.w2[b])) + k_env_floor<T>;
                    v.w2[b]   = v.w1[b];
                    v.w1[b]   = w;
                    const T c = (y > v.env[b]) ? att : rel;
                    v.env[b]  = y + c * (v.env[b] - y);
                }
            }
            v.scalars->hop_sq = sq;
        }

        /// Each band's level in decibels and its prominence over the others' mean, a ratio:
        /// the peak band.
        template <typename T>
        std::uint32_t levels(const howl_view<T>& v) noexcept {
            const std::size_t nb         = v.bands;
            const T           inv_others = T(1) / static_cast<T>(nb - 1);
            T                 sum        = T(0);
            std::size_t       peak       = 0;
            for (std::size_t b = 0; b < nb; ++b) {
                sum += v.env[b];
                v.level[b] = howl_amplitude_db(v.env[b]);
                if (v.env[b] > v.env[peak]) {
                    peak = b;
                }
            }
            for (std::size_t b = 0; b < nb; ++b) {
                const T others  = std::max(sum - v.env[b], T(0)) * inv_others;
                v.prominence[b] = (v.env[b] + k_prominence_floor<T>) / (others + k_prominence_floor<T>);
            }
            v.scalars->peak_band  = static_cast<std::uint32_t>(peak);
            v.scalars->prominence = v.prominence[peak];
            return static_cast<std::uint32_t>(peak);
        }

        /// Each band's line level, the largest of it and its neighbours', into the ring's next slot.
        template <typename T>
        void push_slot(const howl_detector_numbers<T>& n, const howl_view<T>& v) noexcept {
            const std::size_t nb   = v.bands;
            howl_scalars<T>&  s    = *v.scalars;
            T*                slot = v.ring + static_cast<std::size_t>(s.ring_pos) * nb;
            for (std::size_t b = 0; b < nb; ++b) {
                const std::size_t lo = (b == 0) ? 0 : b - 1;
                const std::size_t hi = (b + 1 == nb) ? b : b + 1;
                T                 m  = v.level[lo];
                for (std::size_t k = lo + 1; k <= hi; ++k) {
                    m = std::max(m, v.level[k]);
                }
                slot[b] = m;
            }
            s.ring_pos = (s.ring_pos + 1u == n.slots) ? 0u : s.ring_pos + 1u;
            if (s.ring_count < n.slots) {
                ++s.ring_count;
            }
        }

        /// MuTap's `fit`: band b's least-squares slope over the ring, oldest slot first, and its
        /// sum of squared residuals.
        template <typename T>
        void fit(const howl_view<T>& v, std::uint32_t m, std::size_t b, T& slope, T& rss) noexcept {
            const std::size_t nb   = v.bands;
            T                 mean = T(0);
            std::uint32_t     k    = v.scalars->ring_pos;
            for (std::uint32_t i = 0; i < m; ++i) {
                mean += v.ring[static_cast<std::size_t>(k) * nb + b];
                k = (k + 1u == m) ? 0u : k + 1u;
            }
            mean /= static_cast<T>(m);
            T sl = T(0);
            T ss = T(0);
            k    = v.scalars->ring_pos;
            for (std::uint32_t i = 0; i < m; ++i) {
                const T d = v.ring[static_cast<std::size_t>(k) * nb + b] - mean;
                sl += v.weights[i] * d;
                ss += d * d;
                k = (k + 1u == m) ? 0u : k + 1u;
            }
            const T mt  = static_cast<T>(m);
            const T sxx = mt * (mt * mt - T(1)) / T(12);
            slope       = sl;
            rss         = std::max(ss - sl * sl * sxx, T(0));
        }

        /// What the bands' growth found this hop.
        template <typename T>
        struct rising {
            T             max_rise = T(0);
            std::uint32_t line     = 0;
            bool          growing  = false;
        };

        /// The largest of band b's and its neighbours' values in `x`.
        template <typename T>
        T neighbourhood(const T* x, std::size_t b, std::size_t nb) noexcept {
            const std::size_t lo = (b == 0) ? 0 : b - 1;
            const std::size_t hi = (b + 1 == nb) ? b : b + 1;
            T                 m  = x[lo];
            for (std::size_t k = lo + 1; k <= hi; ++k) {
                m = std::max(m, x[k]);
            }
            return m;
        }

        /// Each prominent band's growth over the full ring, its rise carried from the hop before;
        /// the peak band's slope is the growth.
        template <typename T>
        rising<T> rise(const howl_detector_numbers<T>& n, const howl_view<T>& v, std::uint32_t peak) noexcept {
            const std::size_t nb   = v.bands;
            const bool        full = v.scalars->ring_count == n.slots;
            for (std::size_t b = 0; b < nb; ++b) {
                v.rise_before[b] = v.rise[b];
            }
            rising<T> r;
            v.scalars->growth = T(0);
            for (std::size_t b = 0; b < nb; ++b) {
                v.rise[b] = T(0);
                if (!full) {
                    continue;
                }
                const T pm = neighbourhood(v.prominence, b, nb);
                if (pm < n.prominence && b != peak) {
                    continue;
                }
                const T rp    = neighbourhood(v.rise_before, b, nb);
                T       slope = T(0);
                T       rss   = T(0);
                fit(v, n.slots, b, slope, rss);
                if (b == peak) {
                    v.scalars->growth = slope;
                }
                if (pm >= n.prominence && slope >= n.growth_per_hop && rss <= n.linearity) {
                    v.rise[b] = (rp > T(0)) ? rp + slope : slope;
                    r.growing = true;
                    if (v.rise[b] > r.max_rise) {
                        r.max_rise = v.rise[b];
                        r.line     = static_cast<std::uint32_t>(b);
                    }
                }
            }
            return r;
        }

        /// The hop's power and its ratio to the programme level, which follows the power while
        /// nothing grows.
        template <typename T>
        void track_program(const howl_detector_numbers<T>& n, howl_scalars<T>& s, T pw, bool growing) noexcept {
            s.power = pw;
            if (!s.program_ok) {
                s.program    = pw;
                s.program_ok = true;
            }
            s.level = pw / s.program;
            if (!growing) {
                s.program += n.program_step * (pw - s.program);
            }
        }

        /// The verdict, its hold and the confidence.
        template <typename T>
        void set_trigger(const howl_detector_numbers<T>& n, howl_scalars<T>& s, T max_rise, T pw) noexcept {
            s.trigger = howl_trigger::none;
            if (max_rise >= n.rise_db) {
                s.trigger = howl_trigger::growth;
            }
            else if (n.level_catch && pw >= n.ceiling) {
                s.trigger = howl_trigger::ceiling;
            }
            else if (n.level_catch && s.level >= n.level && s.prominence >= n.level_prominence) {
                s.trigger = howl_trigger::level;
            }
            s.raw = s.trigger != howl_trigger::none;
            if (s.raw) {
                s.hold_left = n.hold_hops;
                s.tripped   = true;
            }
            else if (s.hold_left > 0u) {
                --s.hold_left;
                s.tripped = true;
            }
            else {
                s.tripped = false;
            }
            const T target = s.raw ? T(1) : T(0);
            const T c      = s.raw ? n.confidence_attack : n.confidence_release;
            s.confidence   = target + c * (s.confidence - target);
        }

        /// One hop's decision from the bands' envelopes and the hop's mean square.
        template <typename T>
        void decide(const howl_detector_numbers<T>& n, const howl_view<T>& v, T power) noexcept {
            const std::uint32_t peak = levels(v);
            push_slot(n, v);
            const rising<T>  r = rise(n, v, peak);
            howl_scalars<T>& s = *v.scalars;
            s.max_rise         = r.max_rise;
            s.line_band        = r.growing ? r.line : peak;
            const T pw         = power + k_power_floor<T>;
            track_program(n, s, pw, r.growing);
            set_trigger(n, s, r.max_rise, pw);
        }

        /// The numbers of a checked spec, each by the target's library in T.
        template <typename T>
        howl_detector_numbers<T> numbers_of(const howl_detector_spec<T>& c, T rate, std::size_t hop) noexcept {
            const T                  tick = static_cast<T>(hop) / rate;
            howl_detector_numbers<T> n{};
            n.rate               = rate;
            n.hop                = static_cast<std::uint32_t>(hop);
            n.low_octaves        = std::log2(T(2) * c.f_lo_hz / rate);
            n.high_octaves       = std::log2(T(2) * c.f_hi_hz / rate);
            n.q                  = c.q;
            n.attack             = std::exp(T(-1) / (c.attack * rate));
            n.release            = std::exp(T(-1) / (c.release * rate));
            const T slots        = std::max(std::round(c.growth_window / tick), T(3));
            n.slots              = slots < T(1u << 20u) ? static_cast<std::uint32_t>(slots) : 0u;
            n.loop_frames        = c.loop_period * rate;
            n.growth_db_per_pass = c.growth_db_per_pass;
            n.growth_per_hop     = c.growth_db_per_pass * tick / c.loop_period;
            n.prominence         = std::pow(T(10), c.prominence_db / T(20));
            n.linearity          = static_cast<T>(n.slots) * c.linearity_db * c.linearity_db;
            n.rise_db            = c.rise_db;
            n.level_catch        = c.level_catch;
            n.ceiling            = std::pow(T(10), c.ceiling_db / T(10));
            n.level              = std::pow(T(10), c.level_db / T(10));
            n.level_prominence   = std::pow(T(10), c.level_prominence_db / T(20));
            n.program_step       = T(1) - std::exp(-tick / c.program);
            const T hold         = std::round(c.hold / tick);
            n.hold_hops          = hold < T(1u << 30u) ? static_cast<std::uint32_t>(hold) : (1u << 30u);
            n.confidence_attack  = c.hold > T(0) ? std::exp(-tick / c.hold) : T(0);
            n.confidence_release = c.hold > T(0) ? std::exp(-tick / (T(4) * c.hold)) : T(0);
            return n;
        }

    } // namespace


    template <typename T>
    expected<howl_detector_numbers<T>, status> howl_designed(const howl_detector_spec<T>& spec, T rate,
                                                             std::size_t hop) noexcept {
        const status why = checked(spec, rate, hop);
        if (why != status{}) {
            return unexpected(why);
        }
        const howl_detector_numbers<T> n = numbers_of(spec, rate, hop);
        if (!howl_valid(n)) {
            return unexpected(status::out_of_range);
        }
        return n;
    }


    template <typename T>
    bool howl_stable(const howl_detector_numbers<T>& numbers, std::size_t bands) noexcept {
        for (std::size_t b = 0; b < bands; ++b) {
            T a1 = T(0);
            T a2 = T(0);
            T g  = T(0);
            band(numbers, b, bands, a1, a2, g);
            if (!finite(g) || !(a2 < T(1)) || !(std::fabs(a1) < T(1) + a2)) {
                return false;
            }
        }
        return true;
    }


    template <typename T>
    void howl_reset(const howl_detector_numbers<T>& numbers, const howl_view<T>& v) noexcept {
        for (std::size_t b = 0; b < v.bands; ++b) {
            band(numbers, b, v.bands, v.a1[b], v.a2[b], v.g[b]);
            v.w1[b]          = T(0);
            v.w2[b]          = T(0);
            v.env[b]         = k_env_floor<T>;
            v.level[b]       = T(0);
            v.prominence[b]  = T(0);
            v.rise[b]        = T(0);
            v.rise_before[b] = T(0);
        }
        const std::uint32_t m = numbers.slots;
        for (std::size_t i = 0; i < static_cast<std::size_t>(m) * v.bands; ++i) {
            v.ring[i] = T(0);
        }
        const T mean = T(0.5) * static_cast<T>(m - 1u);
        T       sxx  = T(0);
        for (std::uint32_t k = 0; k < m; ++k) {
            sxx += (static_cast<T>(k) - mean) * (static_cast<T>(k) - mean);
        }
        for (std::uint32_t k = 0; k < m; ++k) {
            v.weights[k] = (static_cast<T>(k) - mean) / sxx;
        }
        *v.scalars = howl_scalars<T>{};
    }


    template <typename T>
    std::uint32_t howl_run(const howl_detector_numbers<T>& numbers, const howl_view<T>& v, const T* in,
                           std::size_t frames, std::size_t stride) noexcept {
        howl_scalars<T>& s    = *v.scalars;
        const T          inv  = T(1) / static_cast<T>(numbers.hop);
        std::uint32_t    hops = 0;
        std::size_t      i    = 0;
        while (i < frames) {
            const std::size_t room = numbers.hop - s.pos;
            const std::size_t len  = (frames - i > room) ? room : frames - i;
            bank(v, in + i * stride, len, stride, numbers.attack, numbers.release);
            i += len;
            s.pos += static_cast<std::uint32_t>(len);
            if (s.pos == numbers.hop) {
                decide(numbers, v, s.hop_sq * inv);
                s.hop_sq = T(0);
                s.pos    = 0;
                ++hops;
            }
        }
        return hops;
    }


    template <typename T>
    T howl_amplitude_db(T x) noexcept {
        if (!finite(x)) {
            return x;
        }
        std::int64_t  exponent = 0;
        std::uint32_t top      = 0;
        if constexpr (std::is_same<T, double>::value) {
            std::uint64_t u = 0;
            std::memcpy(&u, &x, sizeof u);
            exponent = static_cast<std::int64_t>((u >> 52u) & 0x7FFu) - 1023;
            top      = static_cast<std::uint32_t>(((u & 0xFFFFFFFFFFFFFull) | 0x10000000000000ull) >> 21u);
        }
        else {
            std::uint32_t u = 0;
            std::memcpy(&u, &x, sizeof u);
            exponent = static_cast<std::int64_t>((u >> 23u) & 0xFFu) - 127;
            top      = ((u & 0x7FFFFFu) | 0x800000u) << 8u;
        }
        exponent = exponent < -127 ? -127 : (exponent > 127 ? 127 : exponent);
        const std::int64_t b =
            (log2_q7_24(top) - shift_left(std::int32_t{31}, k_log_frac_bits)) + shift_left(exponent, k_log_frac_bits);
        return static_cast<T>(b) * k_db_per_unit<T>;
    }


    template expected<howl_detector_numbers<float>, status>  howl_designed(const howl_detector_spec<float>&, float,
                                                                           std::size_t) noexcept;
    template expected<howl_detector_numbers<double>, status> howl_designed(const howl_detector_spec<double>&, double,
                                                                           std::size_t) noexcept;
    template bool          howl_stable(const howl_detector_numbers<float>&, std::size_t) noexcept;
    template bool          howl_stable(const howl_detector_numbers<double>&, std::size_t) noexcept;
    template void          howl_reset(const howl_detector_numbers<float>&, const howl_view<float>&) noexcept;
    template void          howl_reset(const howl_detector_numbers<double>&, const howl_view<double>&) noexcept;
    template std::uint32_t howl_run(const howl_detector_numbers<float>&, const howl_view<float>&, const float*,
                                    std::size_t, std::size_t) noexcept;
    template std::uint32_t howl_run(const howl_detector_numbers<double>&, const howl_view<double>&, const double*,
                                    std::size_t, std::size_t) noexcept;
    template float         howl_amplitude_db(float) noexcept;
    template double        howl_amplitude_db(double) noexcept;

} // namespace detail


CATENAE_END_NAMESPACE
