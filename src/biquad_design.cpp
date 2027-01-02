/// @file biquad_design.cpp
/// @brief The recursive designers: the cookbook's sections, the Butterworth's, and the latency of
/// the rows a design holds, in double (design-time arithmetic, compiled once).
//
// Copyright 2026 Timothy Place
//
// The cookbook's formulas are Bristow-Johnson's ("Cookbook formulae for audio EQ biquad filter
// coefficients"), with 1 - cos w0 written as 2 sin^2(w0 / 2) and 1 + cos w0 as 2 cos^2(w0 / 2):
// the same numbers in exact arithmetic, without the cancellation that costs a low-frequency
// low-pass its precision. The Butterworth's sections are carried from DspTap at b26a7db
// (butterworth.h's design_butterworth_lowpass; NOTICE.md). A design's latency is read from the rows
// it holds by the scan every designer shares (latency_scan.h), over the response kernel.

#include "catenae/biquad_design.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "catenae/expected.h"
#include "catenae/span.h"
#include "catenae/stage_traits.h"
#include "latency_scan.h"

CATENAE_BEGIN_NAMESPACE


namespace detail {

    namespace {

        constexpr double k_pi = 3.141592653589793238462643383279502884;

        /// The most sections a design holds.
        constexpr std::size_t k_held_sections = 8;

        bool finite(double x) noexcept {
            return x <= std::numeric_limits<double>::max() && x >= -std::numeric_limits<double>::max();
        }

        /// Whether the response reads its gain.
        bool has_gain(biquad_response r) noexcept {
            return r == biquad_response::peaking || r == biquad_response::low_shelf || r == biquad_response::high_shelf;
        }

        /// The row b0, b1, b2, a1, a2 from the unnormalised six.
        biquad_row<double> normalised(double b0, double b1, double b2, double a0, double a1, double a2) noexcept {
            return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
        }

        /// The frequency a response's nominal latency is read at.
        double reference_frequency(const biquad_spec& spec) noexcept {
            if (spec.response == biquad_response::highpass) {
                return 0.5;
            }
            if (spec.response == biquad_response::bandpass_skirt || spec.response == biquad_response::bandpass_peak) {
                return spec.frequency;
            }
            return 0.0;
        }

        /// Whether a response's deviation is read over every frequency.
        bool passes_everywhere(biquad_response r) noexcept {
            return r == biquad_response::allpass || has_gain(r);
        }

    } // namespace

    expected<biquad_row<double>, status> cookbook_section(const biquad_spec& spec, double low) noexcept {
        if (!finite(spec.frequency) || !finite(spec.q) || !(spec.q > 0.0)
            || (has_gain(spec.response) && !finite(spec.gain_db))) {
            return unexpected(status::invalid_argument);
        }
        if (spec.frequency < low || spec.frequency > 0.5 - low) {
            return unexpected(status::out_of_range);
        }
        const double w0    = 2.0 * k_pi * spec.frequency;
        const double cs    = std::cos(w0);
        const double alpha = std::sin(w0) / (2.0 * spec.q);
        const double sh    = std::sin(k_pi * spec.frequency);
        const double ch    = std::cos(k_pi * spec.frequency);
        const double omc   = 2.0 * sh * sh; // 1 - cos w0
        const double opc   = 2.0 * ch * ch; // 1 + cos w0
        switch (spec.response) {
        case biquad_response::lowpass:
            return normalised(omc / 2.0, omc, omc / 2.0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
        case biquad_response::highpass:
            return normalised(opc / 2.0, -opc, opc / 2.0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
        case biquad_response::bandpass_skirt:
            return normalised(spec.q * alpha, 0.0, -spec.q * alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
        case biquad_response::bandpass_peak:
            return normalised(alpha, 0.0, -alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
        case biquad_response::notch:
            return normalised(1.0, -2.0 * cs, 1.0, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
        case biquad_response::allpass:
            return normalised(1.0 - alpha, -2.0 * cs, 1.0 + alpha, 1.0 + alpha, -2.0 * cs, 1.0 - alpha);
        case biquad_response::peaking: {
            const double a = std::pow(10.0, spec.gain_db / 40.0);
            return normalised(1.0 + alpha * a, -2.0 * cs, 1.0 - alpha * a, 1.0 + alpha / a, -2.0 * cs, 1.0 - alpha / a);
        }
        case biquad_response::low_shelf: {
            const double a  = std::pow(10.0, spec.gain_db / 40.0);
            const double sa = 2.0 * std::sqrt(a) * alpha;
            return normalised(a * ((a + 1.0) - (a - 1.0) * cs + sa), 2.0 * a * ((a - 1.0) - (a + 1.0) * cs),
                              a * ((a + 1.0) - (a - 1.0) * cs - sa), (a + 1.0) + (a - 1.0) * cs + sa,
                              -2.0 * ((a - 1.0) + (a + 1.0) * cs), (a + 1.0) + (a - 1.0) * cs - sa);
        }
        case biquad_response::high_shelf: {
            const double a  = std::pow(10.0, spec.gain_db / 40.0);
            const double sa = 2.0 * std::sqrt(a) * alpha;
            return normalised(a * ((a + 1.0) + (a - 1.0) * cs + sa), -2.0 * a * ((a - 1.0) + (a + 1.0) * cs),
                              a * ((a + 1.0) + (a - 1.0) * cs - sa), (a + 1.0) - (a - 1.0) * cs + sa,
                              2.0 * ((a - 1.0) - (a + 1.0) * cs), (a + 1.0) - (a - 1.0) * cs - sa);
        }
        }
        return unexpected(status::invalid_argument); // a value that names no response
    }

    void butterworth_sections(std::size_t order, double cutoff, butterworth_response response,
                              span<biquad_row<double>> out) noexcept {
        const bool        highpass = response == butterworth_response::highpass;
        const double      k        = std::tan(k_pi * cutoff);
        const double      k2       = k * k;
        const std::size_t count    = order / 2;
        const std::size_t single   = order % 2;
        if (single == 1) {
            // The real pole, of (1 - k) / (1 + k), is inside every pair's.
            const double a0 = 1.0 + k;
            const double b0 = (highpass ? 1.0 : k) / a0;
            out[0]          = {b0, highpass ? -b0 : b0, 0.0, (k - 1.0) / a0, 0.0};
        }
        // The section with the largest alpha (lowest Q, smallest radius) runs first.
        for (std::size_t i = 0; i < count; ++i) {
            const std::size_t idx = count - 1 - i;
            const double      alpha =
                2.0 * std::sin(static_cast<double>(2 * idx + 1) * k_pi / (2.0 * static_cast<double>(order)));
            const double a0 = 1.0 + alpha * k + k2;
            const double a1 = 2.0 * (k2 - 1.0) / a0;
            const double a2 = (1.0 - alpha * k + k2) / a0;
            out[single + i] = highpass ? biquad_row<double>{1.0 / a0, -2.0 / a0, 1.0 / a0, a1, a2}
                                       : biquad_row<double>{k2 / a0, 2.0 * k2 / a0, k2 / a0, a1, a2};
        }
        for (std::size_t s = single + count; s < out.size(); ++s) {
            out[s] = {1.0, 0.0, 0.0, 0.0, 0.0};
        }
    }

    namespace {

        /// A row as the kernel reads it. Out of line: where double is software its sums' temporaries
        /// would be in the frame that holds the eight sections.
        CATENAE_NOINLINE void held_section(const biquad_row<double>& row, s_section<double>& out) noexcept {
            out = detail::section_of<double, double>(row);
        }

    } // namespace

    latency_reference cookbook_reference(const biquad_spec& spec) noexcept {
        return {reference_frequency(spec), passes_everywhere(spec.response)};
    }

    stage_latency held_latency(span<const biquad_row<double>> held, latency_reference at) noexcept {
        std::array<s_section<double>, k_held_sections> sections;
        const std::size_t count = held.size() < k_held_sections ? held.size() : k_held_sections;
        for (std::size_t s = 0; s < count; ++s) {
            held_section(held[s], sections[s]);
        }
        return detail::scanned_latency<k_held_sections, double>(span<const s_section<double>>(sections.data(), count),
                                                                detail::response_point_of(at.frequency), at.everywhere);
    }

    namespace {

        /// What 1 / (1 - |p|) is at most for a pole p, the sum of the magnitudes of one pole's
        /// impulse response, or infinity where the difference is not above 0.
        double pole_sum(double room) noexcept {
            return room > 0.0 ? 1.0 / room : std::numeric_limits<double>::infinity();
        }

        /// A bound of the sum of the magnitudes of the impulse response of
        /// (c0 + c1 z^-1 + c2 z^-2) / (1 + a1 z^-1 + a2 z^-2). The response is c0 at frame 0 and
        /// then that of (d1 z^-1 + d2 z^-2) over the denominator, d1 = c1 - c0 a1 and
        /// d2 = c2 - c0 a2, whose frame n is ((d1 p + d2) p^(n-1) - (d1 q + d2) q^(n-1)) / (p - q)
        /// for the poles p and q. Two bounds of its sum, the smaller taken: the numerator's
        /// magnitudes times each pole's sum one after the other, and each pole's own term summed.
        double impulse_sum_bound(double c0, double c1, double c2, double a1, double a2) noexcept {
            const double d1   = c1 - c0 * a1;
            const double d2   = c2 - c0 * a2;
            const double half = -0.5 * a1;
            const double disc = half * half - a2;
            double       sums = 0.0; // 1 / ((1 - |p|)(1 - |q|))
            double       each = std::numeric_limits<double>::infinity();
            if (disc < 0.0) {
                // A conjugate pair of radius sqrt(a2): 1 - sqrt(a2) is (1 - a2) / (1 + sqrt(a2)),
                // which is above 0 wherever a2 is under 1.
                const double im   = std::sqrt(-disc);
                const double room = (1.0 - a2) / (1.0 + std::sqrt(a2));
                sums              = pole_sum(room) * pole_sum(room);
                each              = std::hypot(d1 * half + d2, d1 * im) / im * pole_sum(room);
            }
            else {
                const double r = std::sqrt(disc);
                const double p = half + r;
                const double q = half - r;
                const double o = pole_sum(1.0 - std::fabs(p));
                const double u = pole_sum(1.0 - std::fabs(q));
                sums           = o * u;
                if (r > 0.0) {
                    each = std::fabs((d1 * p + d2) / (2.0 * r)) * o + std::fabs((d1 * q + d2) / (2.0 * r)) * u;
                }
            }
            const double both = (std::fabs(d1) + std::fabs(d2)) * sums;
            // A product of 0 and infinity is not a number, and is no bound: the other is taken.
            const double least = each < both || !(both >= 0.0) ? each : both;
            return std::fabs(c0) + (least >= 0.0 ? least : std::numeric_limits<double>::infinity());
        }

        /// The operations of one section's frame whose result flush-to-zero can take: its five
        /// products and its four sums (the kernel's transposed direct form II).
        constexpr double k_flushed_operations = 9.0;

    } // namespace

    double held_residue_bound(span<const biquad_row<double>> held) noexcept {
        double bound = 0.0;
        for (const biquad_row<double>& c : held) {
            bound = bound * impulse_sum_bound(c[0], c[1], c[2], c[3], c[4])
                    + k_flushed_operations * impulse_sum_bound(1.0, 0.0, 0.0, c[3], c[4]);
        }
        const double most = static_cast<double>(std::numeric_limits<float>::max());
        return bound < most ? bound : most; // false for what is not a number, too
    }

    float held_residue(span<const biquad_row<double>> held, double least) noexcept {
        const double bound = detail::held_residue_bound(held);
        const auto   f     = static_cast<float>((bound > 256.0 ? bound : 256.0) * least);
        return f > 0.0f ? f : std::numeric_limits<float>::denorm_min();
    }

    namespace {

        /// The uniform scan's intervals over [0, 1/2], each pole's scan's intervals about its
        /// angle, and the golden-section steps that refine a scan's largest point.
        constexpr std::size_t k_peak_grid   = 256;
        constexpr std::size_t k_pole_points = 64;
        constexpr int         k_golden      = 32;

        /// |H(f)|^2 of one section: |b0 + b1 z^-1 + b2 z^-2|^2 / |1 + a1 z^-1 + a2 z^-2|^2 at
        /// z^-1 = cos - i sin, z^-2 = cos2 - i sin2, as real squares: no complex division.
        double section_power(const biquad_row<double>& c, double cs, double sn, double cs2, double sn2) noexcept {
            const double br = c[0] + c[1] * cs + c[2] * cs2;
            const double bi = c[1] * sn + c[2] * sn2;
            const double ar = 1.0 + c[3] * cs + c[4] * cs2;
            const double ai = c[3] * sn + c[4] * sn2;
            return (br * br + bi * bi) / (ar * ar + ai * ai);
        }

        /// |the cascade of sections 0 to i| at f, for every i at once into m.
        void partial_magnitudes(span<const biquad_row<double>> s, double f, span<double> m) noexcept {
            const double w  = 2.0 * k_pi * f;
            const double cs = std::cos(w);
            const double sn = std::sin(w);
            const double c2 = cs * cs - sn * sn; // cos 2w
            const double s2 = 2.0 * sn * cs;     // sin 2w
            double       p  = 1.0;
            for (std::size_t i = 0; i < s.size(); ++i) {
                p *= section_power(s[i], cs, sn, c2, s2);
                m[i] = std::sqrt(p);
            }
        }

        /// |the cascade of sections 0 to i| at f.
        double partial_magnitude(span<const biquad_row<double>> s, std::size_t i, double f) noexcept {
            const double w  = 2.0 * k_pi * f;
            const double cs = std::cos(w);
            const double sn = std::sin(w);
            const double c2 = cs * cs - sn * sn;
            const double s2 = 2.0 * sn * cs;
            double       p  = 1.0;
            for (std::size_t j = 0; j <= i; ++j) {
                p *= section_power(s[j], cs, sn, c2, s2);
            }
            return std::sqrt(p);
        }

        /// The largest |partial i| found by golden section in [lo, hi], its ends included.
        double refine(span<const biquad_row<double>> s, std::size_t i, double lo, double hi) noexcept {
            constexpr double inv_phi = 0.6180339887498949;
            double           best    = std::fmax(partial_magnitude(s, i, lo), partial_magnitude(s, i, hi));
            for (int step = 0; step < k_golden; ++step) {
                const double m1 = hi - inv_phi * (hi - lo);
                const double m2 = lo + inv_phi * (hi - lo);
                if (partial_magnitude(s, i, m1) < partial_magnitude(s, i, m2)) {
                    lo = m1;
                }
                else {
                    hi = m2;
                }
            }
            return std::fmax(best, partial_magnitude(s, i, 0.5 * (lo + hi)));
        }

        /// n + 1 points from f0 to f1: each partial's largest, refined about its point, raises
        /// its peak. A largest below 0.98 of the peak found so far is not refined: a pole's scan
        /// samples its resonance within 0.8 % of its top (a step of a quarter of its bandwidth),
        /// so such a scan cannot hold the peak, and the refinements are most of from_spec()'s cost.
        void scan(span<const biquad_row<double>> s, double f0, double f1, std::size_t n, span<double> peaks) noexcept {
            std::array<double, 8>        m{};
            std::array<double, 8>        top{};
            std::array<std::uint16_t, 8> at{}; // n is at most 1,024
            for (std::size_t g = 0; g <= n; ++g) {
                partial_magnitudes(s, f0 + (f1 - f0) * static_cast<double>(g) / static_cast<double>(n),
                                   span<double>(m.data(), s.size()));
                for (std::size_t i = 0; i < s.size(); ++i) {
                    if (m[i] > top[i]) {
                        top[i] = m[i];
                        at[i]  = static_cast<std::uint16_t>(g);
                    }
                }
            }
            const double step = (f1 - f0) / static_cast<double>(n);
            for (std::size_t i = 0; i < s.size(); ++i) {
                const double c         = f0 + step * static_cast<double>(at[i]);
                const double lo        = at[i] > 0 ? c - step : f0;
                const double hi        = at[i] < n ? c + step : f1;
                const bool   contender = top[i] >= 0.98 * peaks[i];
                peaks[i] = std::fmax(peaks[i], contender ? std::fmax(top[i], refine(s, i, lo, hi)) : top[i]);
            }
        }

    } // namespace

    void cascade_partial_peaks(span<const biquad_row<double>> sections, span<double> peaks) noexcept {
        for (double& p : peaks) {
            p = 0.0;
        }
        scan(sections, 0.0, 0.5, k_peak_grid, peaks);
        // A resonance can be narrower than the uniform scan's step: each complex pole pair's
        // angle is scanned again over 8 of its bandwidths, 1 - r, either side.
        for (const biquad_row<double>& c : sections) {
            if (!(c[4] > 0.0)) {
                continue;
            }
            const double r  = std::sqrt(c[4]);
            const double cs = -c[3] / (2.0 * r);
            if (!(cs > -1.0 && cs < 1.0)) {
                continue;
            }
            const double fp   = std::acos(cs) / (2.0 * k_pi);
            const double half = 8.0 * (1.0 - r) / (2.0 * k_pi);
            const double lo   = std::fmax(0.0, fp - half);
            const double hi   = std::fmin(0.5, fp + half);
            if (hi > lo) {
                scan(sections, lo, hi, k_pole_points, peaks);
            }
        }
    }

    double linf_scale(span<biquad_row<double>> sections) noexcept {
        std::array<double, 8> peaks{};
        const std::size_t     k = sections.size();
        cascade_partial_peaks(span<const biquad_row<double>>(sections.data(), k), span<double>(peaks.data(), k));
        scale_to_peaks(sections, span<const double>(peaks.data(), k));
        return peaks[k - 1];
    }

    void scale_to_peaks(span<biquad_row<double>> sections, span<const double> peaks) noexcept {
        const std::size_t k      = sections.size();
        double            before = 1.0; // the peak of the partial cascade ahead of the section, unscaled
        for (std::size_t i = 0; i + 1 < k; ++i) {
            if (!(peaks[i] > 0.0)) {
                before = 1.0; // a partial cascade that passes nothing has no level to set
                continue;
            }
            const double g = before / peaks[i];
            for (std::size_t j = 0; j < 3; ++j) {
                sections[i][j] *= g;
            }
            before = peaks[i];
        }
        // The last section carries the rest, so the whole cascade is the design's: the
        // product of the gains telescopes to 1 / (the peak ahead of it).
        for (std::size_t j = 0; j < 3; ++j) {
            sections[k - 1][j] *= before;
        }
    }

    namespace {

        /// Whether a + b + c is nothing beside its terms: within 2^-40 of their magnitudes, far
        /// above double's rounding of a designed zero and far below any other numerator's sum
        /// (a notch at the lowest frequency, 1e-4 of the rate, sums to 4e-7 of its terms).
        bool sums_to_nothing(double a, double b, double c) noexcept {
            return std::fabs(a + b + c) <= (std::fabs(a) + std::fabs(b) + std::fabs(c)) * 0x1p-40;
        }

        /// A rounded numerator given the zero its exact one has at z = 1 (its coefficients sum
        /// to nothing) or at z = -1 (they do with b1's sign turned), where three roundings left
        /// a sum of up to an LSB. The rounded b1 is kept and b2 takes what b0 leaves of it, at
        /// most an LSB from its own rounding: the zero is exact, and the sum at the other end
        /// of the band, twice b1, is within an LSB of the exact one where it was within 1.5.
        /// False where that b2 leaves the word, which only a b2 at the word's end can.
        bool keep_zeros(const biquad_row<double>& exact, biquad_row<std::int32_t>& row) noexcept {
            const bool at_dc      = sums_to_nothing(exact[0], exact[1], exact[2]);
            const bool at_nyquist = sums_to_nothing(exact[0], -exact[1], exact[2]);
            if (!at_dc && !at_nyquist) {
                return true;
            }
            const std::int64_t outer = at_dc ? -std::int64_t{row[1]} : std::int64_t{row[1]};
            const std::int64_t b2    = outer - std::int64_t{row[0]};
            if (b2 < std::numeric_limits<std::int32_t>::min() || b2 > std::numeric_limits<std::int32_t>::max()) {
                return false;
            }
            row[2] = static_cast<std::int32_t>(b2);
            return true;
        }

    } // namespace

    int to_q2_30(span<const biquad_row<double>> exact, span<biquad_row<std::int32_t>> rows) noexcept {
        constexpr double k_one = 1073741824.0; // 2^30
        const auto       fits  = [](double v, std::int32_t& out) noexcept {
            constexpr double k_lo = -2147483648.0;                           // -2^31
            constexpr double k_hi = 2147483648.0;                            // 2^31
            const double     r    = std::trunc(v < 0.0 ? v - 0.5 : v + 0.5); // half away from zero
            const bool       ok   = r >= k_lo && r < k_hi;
            out                   = ok ? static_cast<std::int32_t>(r) : 0;
            return ok;
        };
        const std::size_t last = exact.size() - 1;
        bool              ok   = true;
        for (std::size_t s = 0; s < exact.size(); ++s) {
            for (std::size_t j = s == last ? 3 : 0; j < 5; ++j) {
                ok = fits(exact[s][j] * k_one, rows[s][j]) && ok;
            }
            ok = (s == last || !ok || keep_zeros(exact[s], rows[s])) && ok;
        }
        if (!ok) {
            return -1;
        }
        // The last numerator times 2^-k, exact in double, for the least k that fits.
        for (int k = 0; k <= k_max_gain_shift; ++k) {
            const double scale = std::ldexp(k_one, -k);
            bool         all   = true;
            for (std::size_t j = 0; j < 3; ++j) {
                all = fits(exact[last][j] * scale, rows[last][j]) && all;
            }
            if (all && keep_zeros(exact[last], rows[last])) {
                return k;
            }
        }
        return -1;
    }

} // namespace detail


CATENAE_END_NAMESPACE
