/// @file iir_numbers.h
/// @brief The numbers a recursive design states beside its coefficients that need libm or a
/// long decay loop: the delay at DC and its deviation over the passband, the flush window in
/// each format, and the practical tail. The generator computes them on the hosted Linux leg, as
/// SampleRateTap computes the first three at run time, and writes them as constants.
//
// Copyright 2026 Timothy Place
//
// From SampleRateTap's rational/iir_stage.h and guard_band.h at 4496888 and DspTap's
// iir_design.h and iir_kernels.h at 4b30a02 (NOTICE.md): the group delays
// (allpass1_cascade_group_delay, halfband_group_delay, sections_group_delay), the deviation
// from DC (deviation_from_dc, and the guard band's loop of 1024 points), the floating flush
// window (floating_flush_frames), the fixed-point ones (fixed_first_order_decay over the
// kernel's own Q15 and Q31 arithmetic, fixed_near_linear_decay, the guard band's window_from).
// The practical tails are catenae's rules: a stage by 2's or by 3's the frames after which what any
// input within full scale leaves is 120 dB below it, from the paths' impulse responses (the
// maintainer's choice of 2026-12-06, where C7's third part had counted 120 dB of decay through the
// largest pole radius and a frame a section), and the Chebyshev II's by recursive_tail.h's decay
// search, as a biquad design's is.
// The three-path third-band's delay and fixed-point window are catenae's own (D57), the
// half-band's written for three paths.

#ifndef CATENAE_TOOLS_TABLEGEN_IIR_NUMBERS_H
#define CATENAE_TOOLS_TABLEGEN_IIR_NUMBERS_H

#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "catenae/detail/biquad_kernel.h"
#include "catenae/detail/iir_fixed.h"
#include "catenae/detail/recursive_tail.h"
#include "catenae/detail/shift.h"
#include "catenae/sample_traits.h"
#include "iir_design.h"
#include "iir_thirdband_design.h"

namespace catenae_tablegen {

    /// std::numbers::pi and std::numbers::ln2, C++20's, as the doubles their literals round to.
    constexpr double k_pi  = 3.141592653589793238462643383279502884;
    constexpr double k_ln2 = 0.693147180559945309417232121458176568;

    /// The formats a stage runs, in the order the generated arrays hold them (Q4.27 runs Q31's).
    enum format_index : std::size_t { f32 = 0, f64 = 1, q15 = 2, q31 = 3 };

    /// The fractional bits of the recursive states: Q2.29 in Q15, Q2.60 in Q31.
    constexpr int k_state_frac_bits[4] = {0, 0, 29, 60};

    // ---- Group delays (DspTap's, at run time with libm) ----

    /// The group delay of a cascade of (a + w^-1) / (1 + a w^-1), in path samples.
    inline double allpass1_cascade_group_delay(const double* a, std::size_t n, double theta) noexcept {
        double tau = 0.0;
        for (std::size_t i = 0; i < n; ++i) {
            const double c = a[i];
            tau += (1.0 - c * c) / (1.0 + 2.0 * c * std::cos(theta) + c * c);
        }
        return tau;
    }

    /// That cascade's response.
    inline std::complex<double> allpass1_cascade_response(const double* a, std::size_t n, double theta) noexcept {
        const std::complex<double> wi = std::polar(1.0, -theta);
        std::complex<double>       r  = 1.0;
        for (std::size_t i = 0; i < n; ++i) {
            r *= (a[i] + wi) / (1.0 + a[i] * wi);
        }
        return r;
    }

    /// The nonlinear half-band's group delay at f (cycles per high-rate sample), in high-rate
    /// samples: -d arg H / d omega from the paths' delays.
    inline double nonlinear_group_delay(const nonlinear_halfband_design& d, double f) noexcept {
        std::array<double, k_max_halfband_coefficients> p0{};
        std::array<double, k_max_halfband_coefficients> p1{};
        const std::size_t                               n0 = d.path_size(0);
        const std::size_t                               n1 = d.path_size(1);
        for (std::size_t i = 0; i < n0; ++i) {
            p0[i] = d.path_coefficient(0, i);
        }
        for (std::size_t i = 0; i < n1; ++i) {
            p1[i] = d.path_coefficient(1, i);
        }
        const double               theta = 4.0 * k_pi * f;
        const auto                 a0    = allpass1_cascade_response(p0.data(), n0, theta);
        const auto                 a1    = allpass1_cascade_response(p1.data(), n1, theta);
        const double               t0    = 2.0 * allpass1_cascade_group_delay(p0.data(), n0, theta);
        const double               t1    = 2.0 * allpass1_cascade_group_delay(p1.data(), n1, theta);
        const std::complex<double> zi    = std::polar(1.0, -2.0 * k_pi * f);
        const std::complex<double> j{0.0, 1.0};
        const std::complex<double> h  = 0.5 * (a0 + a1 * zi);
        const std::complex<double> dh = 0.5 * (-j * t0 * a0 - j * (1.0 + t1) * a1 * zi);
        return -std::imag(dh / h);
    }

    /// The nonlinear third-band's group delay at f (cycles per high-rate sample), in high-rate
    /// samples, the same way: path k's phase falls at k plus 3 times its cascade's delay, and
    /// the 1/3 of the sum cancels.
    inline double nonlinear_group_delay(const nonlinear_thirdband_design& d, double f) noexcept {
        const double               theta = 6.0 * k_pi * f;
        const std::complex<double> j{0.0, 1.0};
        std::complex<double>       h  = 0.0;
        std::complex<double>       dh = 0.0;
        for (std::size_t k = 0; k < k_thirdband_paths; ++k) {
            const double*              a  = d.coefficients.data() + d.path_offset(k);
            const std::size_t          n  = d.path_size(k);
            const double               kd = static_cast<double>(k);
            const std::complex<double> ak =
                allpass1_cascade_response(a, n, theta) * std::polar(1.0, -2.0 * k_pi * f * kd);
            const double tk = kd + 3.0 * allpass1_cascade_group_delay(a, n, theta);
            h += ak;
            dh += -j * tk * ak;
        }
        return -std::imag(dh / h);
    }

    /// A cascade of sections' group delay at f, cycles per sample, in samples.
    inline double sections_group_delay(const cheby2_design& d, double f) noexcept {
        const std::complex<double> zi  = std::polar(1.0, -2.0 * k_pi * f);
        const std::complex<double> zi2 = zi * zi;
        double                     tau = 0.0;
        for (std::size_t i = 0; i < d.count; ++i) {
            const iir_section&         c = d.sections[i];
            const std::complex<double> b = c.b0 + c.b1 * zi + c.b2 * zi2;
            const std::complex<double> a = 1.0 + c.a1 * zi + c.a2 * zi2;
            tau += std::real((c.b1 * zi + 2.0 * c.b2 * zi2) / b) - std::real((c.a1 * zi + 2.0 * c.a2 * zi2) / a);
        }
        return tau;
    }

    /// The largest |tau(edge g / points) - tau(0)| for g = 1 to points: a passband delay's
    /// deviation from its value at DC (SampleRateTap's: 256 points for a half-band, 1024 for the
    /// guard band filter).
    template <typename F>
    double deviation_from_dc(F tau, double edge, int points) noexcept {
        const double t0    = tau(0.0);
        double       worst = 0.0;
        for (int g = 1; g <= points; ++g) {
            const double dev = std::fabs(tau(edge * static_cast<double>(g) / static_cast<double>(points)) - t0);
            worst            = dev > worst ? dev : worst;
        }
        return worst;
    }

    // ---- Flush windows (SampleRateTap's) ----

    /// Path frames from Float's largest finite value to its smallest normal through the pole
    /// radius r, plus a frame a section (DspTap's floating_flush_frames).
    template <typename Float>
    std::size_t floating_flush_frames(double r, std::size_t sections) noexcept {
        const double span = std::log(static_cast<double>(std::numeric_limits<Float>::max()))
                            - std::log(static_cast<double>(std::numeric_limits<Float>::min()));
        return static_cast<std::size_t>(std::ceil(span / -std::log(r))) + sections;
    }

    /// One zero-input step of a one-multiplier section in Q15, y = floor(a (0 - y1) / 2^31), its
    /// state a Q2.29 int32 (DspTap's iir_traits<int16_t>::allpass1).
    inline std::int32_t allpass1_q15_step(std::int32_t u, std::int32_t a) noexcept {
        const std::int64_t p = static_cast<std::int64_t>(a) * (std::int64_t{0} - u);
        return static_cast<std::int32_t>(catenae::detail::shift_right(p, 31));
    }

    /// The same in Q31, the state a Q2.60 int64 and the 96-bit product exact (mul_q31_floor).
    inline std::int64_t allpass1_q31_step(std::int64_t u, std::int32_t a) noexcept {
        const std::int64_t d  = std::int64_t{0} - u;
        const std::int64_t dh = catenae::detail::shift_right(d, 32);
        const auto         dl = static_cast<std::int64_t>(static_cast<std::uint64_t>(d) & 0xffffffffu);
        const std::int64_t ph = static_cast<std::int64_t>(a) * dh;
        const std::int64_t pl = static_cast<std::int64_t>(a) * dl;
        return catenae::detail::twos_complement<std::int64_t>(
            (static_cast<std::uint64_t>(ph) << 1u) + static_cast<std::uint64_t>(catenae::detail::shift_right(pl, 31)));
    }

    /// A one-multiplier section's longest zero-input decay to an exactly zero state from the
    /// full headroom, both ends of the range (SampleRateTap's fixed_first_order_decay's section).
    template <int Format>
    std::size_t first_order_decay(double a) noexcept {
        const std::int32_t q     = catenae::round_sat<std::int32_t>(a * 2147483648.0); // Q0.31
        std::size_t        worst = 0;
        if constexpr (Format == q15) {
            const std::int64_t top = std::int64_t{1} << 31u;
            for (const std::int64_t start : {top - 1, -top}) {
                auto        u = static_cast<std::int32_t>(start);
                std::size_t n = 0;
                while (u != 0 && n < 100000) {
                    u = allpass1_q15_step(u, q);
                    ++n;
                }
                worst = n > worst ? n : worst;
            }
        }
        else {
            const std::int64_t top = std::int64_t{1} << 62u;
            for (const std::int64_t start : {top - 1, -top}) {
                std::int64_t u = start;
                std::size_t  n = 0;
                while (u != 0 && n < 100000) {
                    u = allpass1_q31_step(u, q);
                    ++n;
                }
                worst = n > worst ? n : worst;
            }
        }
        return worst;
    }

    /// The nonlinear half-band's fixed-point path frames: per path 1 plus its sections' decays,
    /// the longer path.
    template <int Format>
    std::size_t fixed_first_order_frames(const nonlinear_halfband_design& d) noexcept {
        std::size_t p0 = 1;
        std::size_t p1 = 1;
        for (std::size_t i = 0; i < d.path_size(0); ++i) {
            p0 += first_order_decay<Format>(d.path_coefficient(0, i));
        }
        for (std::size_t i = 0; i < d.path_size(1); ++i) {
            p1 += first_order_decay<Format>(d.path_coefficient(1, i));
        }
        return p0 > p1 ? p0 : p1;
    }

    /// The nonlinear third-band's: per path 1 plus its sections' decays, the longest path. A
    /// decay starts from the state word's full range, so the third guard bit (Q3.28, Q3.59)
    /// changes no count.
    template <int Format>
    std::size_t fixed_first_order_frames(const nonlinear_thirdband_design& d) noexcept {
        std::size_t longest = 0;
        for (std::size_t k = 0; k < k_thirdband_paths; ++k) {
            std::size_t frames = 1;
            for (std::size_t i = 0; i < d.path_size(k); ++i) {
                frames += first_order_decay<Format>(d.path_coefficient(k, i));
            }
            longest = frames > longest ? frames : longest;
        }
        return longest;
    }

    /// A section's magnitude-truncated decay through its pole radius from the full headroom to
    /// one LSB, plus a frame: ceil((F + 2) ln 2 / ln(1 / r)) + 1, or 1 for r <= 0.
    inline std::size_t radius_decay(double r, int frac_bits) noexcept {
        const double span = static_cast<double>(frac_bits + 2) * k_ln2;
        return r <= 0.0 ? std::size_t{1} : static_cast<std::size_t>(std::ceil(span / -std::log(r))) + 1;
    }

    /// The near-linear half-band's fixed-point decay (SampleRateTap's fixed_near_linear_decay):
    /// 1 plus each section's radius decay; its window doubles it.
    inline std::size_t fixed_near_linear_decay(const double* c, int order, int frac_bits) noexcept {
        const auto  n2    = static_cast<std::size_t>(order / 2);
        std::size_t total = 1;
        for (std::size_t i = 0; i < n2; ++i) {
            const double c1   = c[2 * i];
            const double c2   = c[2 * i + 1];
            const double disc = c1 * c1 - 4.0 * c2;
            const double r    = disc < 0.0 ? std::sqrt(c2) : 0.5 * (std::fabs(c1) + std::sqrt(disc));
            total += radius_decay(r, frac_bits);
        }
        if (order % 2 != 0) {
            total += radius_decay(std::fabs(c[2 * n2]), frac_bits);
        }
        return total;
    }

    /// The Chebyshev II's fixed-point window (SampleRateTap's guard band window_from): twice 1
    /// plus each section's radius decay.
    inline std::size_t fixed_cheby2_frames(const cheby2_design& d, int frac_bits) noexcept {
        std::size_t sum = 1;
        for (std::size_t i = 0; i < d.count; ++i) {
            sum += radius_decay(d.pole_radius[i], frac_bits);
        }
        return 2 * sum;
    }

    // ---- Practical tails (catenae's) ----

    /// A path of a recursive stage by 2 or by 3 at the path rate: a pure delay of `pad` frames,
    /// then second-order allpass sections, (c1, c2) each, then first-order ones, a each.
    struct allpass_path {
        std::size_t         pad = 0;
        std::vector<double> second;
        std::vector<double> first;
    };

    /// A near-linear path: a pad, then `order` coefficients in the tables' form, (c1, c2) per
    /// second-order section and c1 of a first-order one when the order is odd.
    inline allpass_path near_linear_path(std::size_t pad, const double* c, std::size_t order) {
        allpass_path p;
        p.pad = pad;
        p.second.assign(c, c + 2 * (order / 2));
        if (order % 2 != 0) {
            p.first.push_back(c[order - 1]);
        }
        return p;
    }

    /// A path's impulse response, `frames` path frames of it, in double: y = c2 (x - y2) + c1 (x1
    /// - y1) + x2 at a second-order section and y = x1 + a (x - y1) at a first-order one, the
    /// kernel's forms.
    inline std::vector<double> path_impulse_response(const allpass_path& p, std::size_t frames) {
        const std::size_t   n2 = p.second.size() / 2;
        std::vector<double> s2(4 * n2, 0.0);             // x1, x2, y1, y2 of each second-order section
        std::vector<double> s1(2 * p.first.size(), 0.0); // x1, y1 of each first-order section
        std::vector<double> h(frames, 0.0);
        for (std::size_t n = 0; n < frames; ++n) {
            double x = n == p.pad ? 1.0 : 0.0;
            for (std::size_t i = 0; i < n2; ++i) {
                double*      s = &s2[4 * i];
                const double y = p.second[2 * i + 1] * (x - s[3]) + p.second[2 * i] * (s[0] - s[2]) + s[1];
                s[1]           = s[0];
                s[0]           = x;
                s[3]           = s[2];
                s[2]           = y;
                x              = y;
            }
            for (std::size_t i = 0; i < p.first.size(); ++i) {
                double*      s = &s1[2 * i];
                const double y = s[0] + p.first[i] * (x - s[1]);
                s[0]           = x;
                s[1]           = y;
                x              = y;
            }
            h[n] = x;
        }
        return h;
    }

    /// Path frames after which what any input within full scale leaves is within `limit` of full
    /// scale, 10^-6 or 120 dB below by default, less `delay`: the smallest m at which the sum of
    /// |h(n)| over n >= m is at most `limit` for every path, h the path's impulse response with
    /// its pad, so that what a path writes m frames after its last input is no larger, a
    /// decimator's mean of the paths no larger than the largest. The responses run eight times
    /// 120 dB through the largest pole radius r past the delays, and the sums are taken from the
    /// end, so what is cut is far below their rounding.
    inline std::size_t practical_path_frames(const std::vector<allpass_path>& paths, double r, std::size_t delay,
                                             double limit = 1e-6) {
        std::size_t padded = delay;
        for (const allpass_path& p : paths) {
            padded = p.pad > padded ? p.pad : padded;
        }
        const auto  frames = 8 * static_cast<std::size_t>(std::ceil(std::log(1e6) / -std::log(r))) + padded + 64;
        std::size_t most   = delay + 1;
        for (const allpass_path& p : paths) {
            const std::vector<double> h   = path_impulse_response(p, frames);
            double                    sum = 0.0;
            for (std::size_t n = frames; n-- > 0;) {
                sum += std::fabs(h[n]);
                if (sum > limit) {
                    most = n + 1 > most ? n + 1 : most;
                    break;
                }
            }
        }
        return most - delay;
    }

    /// The most a joint of a path of first-order sections, y = x1 + a (x - y1), holds when its
    /// products round to a grid and its sums are exact, as in a floating format's subnormals: half a
    /// step from each section's rounding, through 1 / (1 + a w^-1) and every section after it, the
    /// largest over the joints of half the sum of those responses' L1 norms, in steps. Once a
    /// signal's exact response is far below a step, which a floating format's flush window leaves
    /// with any input within full scale, no joint is larger. The responses run eight times 120 dB
    /// through the largest pole radius r.
    inline double allpass1_rounding_bound(const double* a, std::size_t n, double r) {
        const auto          frames = 8 * static_cast<std::size_t>(std::ceil(std::log(1e6) / -std::log(r))) + 64;
        std::vector<double> bound(n, 0.0);
        for (std::size_t i = 0; i < n; ++i) {
            std::vector<double> x1(n, 0.0);
            std::vector<double> y1(n, 0.0);
            std::vector<double> l1(n, 0.0);
            for (std::size_t t = 0; t < frames; ++t) {
                double x = 0.0;
                for (std::size_t k = i; k < n; ++k) {
                    const double y = x1[k] + a[k] * (x - y1[k]) + (k == i && t == 0 ? 1.0 : 0.0);
                    x1[k]          = x;
                    y1[k]          = y;
                    x              = y;
                    l1[k] += std::fabs(y);
                }
            }
            for (std::size_t k = i; k < n; ++k) {
                bound[k] += 0.5 * l1[k];
            }
        }
        double most = 0.0;
        for (const double b : bound) {
            most = b > most ? b : most;
        }
        return most;
    }

    /// The Chebyshev II's practical tail in a format: recursive_tail.h's search over its sections
    /// as the format rounds them (float's conversion, or Q2.30 for the fixed formats).
    template <std::size_t K>
    std::size_t cheby2_practical_frames(const cheby2_design& d, std::size_t format) noexcept {
        std::array<catenae::detail::biquad_row<double>, K> rows{};
        for (std::size_t i = 0; i < K; ++i) {
            const iir_section& s    = d.sections[i];
            const double       v[5] = {s.b0, s.b1, s.b2, s.a1, s.a2};
            for (std::size_t j = 0; j < 5; ++j) {
                if (format == f32) {
                    rows[i][j] = static_cast<double>(static_cast<float>(v[j]));
                }
                else if (format == f64) {
                    rows[i][j] = v[j];
                }
                else {
                    rows[i][j] =
                        static_cast<double>(catenae::round_sat<std::int32_t>(v[j] * 1073741824.0)) / 1073741824.0;
                }
            }
        }
        return catenae::detail::practical_tail_frames<K>(rows);
    }

} // namespace catenae_tablegen

#endif // CATENAE_TOOLS_TABLEGEN_IIR_NUMBERS_H
