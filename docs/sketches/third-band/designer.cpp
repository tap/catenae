// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/third-band, E1): a designer for the nonlinear three-path third-band,
//   H(z) = 1/3 [A0(z^3) + z^-1 A1(z^3) + z^-2 A2(z^3)],
// each path first-order allpass sections (a + w^-1) / (1 + a w^-1) in w = z^3, in double over the
// table generator's libm-free cx_math.h, so its output can be the same bits on every host.
//
// Method: ascending coefficients dealt to the paths in turn (path 0, 1, 2, 0, ...), then Lawson's
// reweighted least squares on the complex response over the stopband 1/3 +- f_pass, each least
// squares by Levenberg and Marquardt's damped Gauss-Newton with an analytic Jacobian. Every count is
// fixed and nothing is seeded. For each profile and design divisor it prints the smallest design
// that meets A + 1 dB, with every coefficient in hexadecimal.
//
//   g++ -std=c++17 -O2 -ffp-contract=off -I tools/tablegen docs/sketches/third-band/designer.cpp -o designer
//   ./designer            # the sixteen designs
//   ./designer --json     # the same, as JSON for compare_designer.py

#include <array>
#include <cstddef>
#include <cstdio>
#include <cstring>

#include "cx_math.h"

namespace {

    namespace cx = catenae_tablegen::cx;

    constexpr std::size_t k_paths       = 3;
    constexpr std::size_t k_max         = 16;     // the most coefficients tried
    constexpr std::size_t k_grid        = 600;    // design points, crowded toward both edges
    constexpr int         k_lawson      = 120;    // reweightings
    constexpr int         k_inner       = 24;     // damped Gauss-Newton steps a reweighting
    constexpr std::size_t k_fine        = 400001; // measuring points, uniform
    constexpr double      k_margin_db   = 1.0;    // the library's (iir_design.h)
    constexpr double      k_low         = 1.0e-6; // a coefficient's bounds
    constexpr double      k_high        = 1.0 - 1.0e-6;
    constexpr int         k_delay_steps = 256;    // deviation_from_dc's points (iir_tables.cpp)

    struct cplx {
        double re;
        double im;
    };

    cplx mul(cplx a, cplx b) noexcept {
        return {a.re * b.re - a.im * b.im, a.re * b.im + a.im * b.re};
    }

    cplx div(cplx a, cplx b) noexcept {
        const double d = b.re * b.re + b.im * b.im;
        return {(a.re * b.re + a.im * b.im) / d, (a.im * b.re - a.re * b.im) / d};
    }

    /// Sections per path when n coefficients are dealt in turn.
    std::array<std::size_t, k_paths> split_of(std::size_t n) noexcept {
        return {(n + 2) / 3, (n + 1) / 3, n / 3};
    }

    /// Where path k's sections start, the coefficients held path after path.
    std::array<std::size_t, k_paths> offsets_of(const std::array<std::size_t, k_paths>& split) noexcept {
        return {0, split[0], split[0] + split[1]};
    }

    /// H at f (cycles per sample of the higher rate), and its derivative by each coefficient.
    cplx response(const double* a, std::size_t n, double f, cplx* dh) noexcept {
        const auto split   = split_of(n);
        const auto offsets = offsets_of(split);
        const cplx w{cx::cos_pi(6.0 * f), -cx::sin_pi(6.0 * f)}; // w^-1 = e^(-j 2 pi 3 f)
        const cplx one_minus_w2{1.0 - (w.re * w.re - w.im * w.im), -2.0 * w.re * w.im};
        cplx       h{0.0, 0.0};
        for (std::size_t k = 0; k < k_paths; ++k) {
            const double kd = static_cast<double>(k);
            cplx         p{cx::cos_pi(2.0 * kd * f), -cx::sin_pi(2.0 * kd * f)}; // z^-k
            std::array<cplx, k_max> g{};
            for (std::size_t i = 0; i < split[k]; ++i) {
                const double c   = a[offsets[k] + i];
                const cplx   num = {c + w.re, w.im};
                const cplx   den = {1.0 + c * w.re, c * w.im};
                p                = mul(p, div(num, den));
                g[i]             = div(one_minus_w2, mul(num, den)); // d(section)/dc over the section
            }
            h.re += p.re / 3.0;
            h.im += p.im / 3.0;
            if (dh != nullptr) {
                for (std::size_t i = 0; i < split[k]; ++i) {
                    const cplx d       = mul(p, g[i]);
                    dh[offsets[k] + i] = {d.re / 3.0, d.im / 3.0};
                }
            }
        }
        return h;
    }

    /// Solves the symmetric positive definite m x = b in place by Cholesky; false if it is not.
    bool solve(std::array<std::array<double, k_max>, k_max>& m, std::array<double, k_max>& b, std::size_t n) noexcept {
        for (std::size_t j = 0; j < n; ++j) {
            double d = m[j][j];
            for (std::size_t k = 0; k < j; ++k) {
                d -= m[j][k] * m[j][k];
            }
            if (!(d > 0.0)) {
                return false;
            }
            m[j][j] = cx::sqrt(d);
            for (std::size_t i = j + 1; i < n; ++i) {
                double s = m[i][j];
                for (std::size_t k = 0; k < j; ++k) {
                    s -= m[i][k] * m[j][k];
                }
                m[i][j] = s / m[j][j];
            }
        }
        for (std::size_t i = 0; i < n; ++i) {
            double s = b[i];
            for (std::size_t k = 0; k < i; ++k) {
                s -= m[i][k] * b[k];
            }
            b[i] = s / m[i][i];
        }
        for (std::size_t i = n; i-- > 0;) {
            double s = b[i];
            for (std::size_t k = i + 1; k < n; ++k) {
                s -= m[k][i] * b[k];
            }
            b[i] = s / m[i][i];
        }
        return true;
    }

    struct grid {
        std::array<double, k_grid> f;
        std::array<double, k_grid> weight;
    };

    /// The weighted sum of squares of H over the grid.
    double cost(const double* a, std::size_t n, const grid& g) noexcept {
        double sum = 0.0;
        for (std::size_t j = 0; j < k_grid; ++j) {
            const cplx h = response(a, n, g.f[j], nullptr);
            sum += g.weight[j] * g.weight[j] * (h.re * h.re + h.im * h.im);
        }
        return sum;
    }

    /// k_inner damped Gauss-Newton steps on the weighted least squares, in place.
    void least_squares(double* a, std::size_t n, const grid& g) noexcept {
        double lambda  = 1.0e-3;
        double current = cost(a, n, g);
        for (int step = 0; step < k_inner; ++step) {
            std::array<std::array<double, k_max>, k_max> jtj{};
            std::array<double, k_max>                    jtr{};
            std::array<cplx, k_max>                      dh{};
            for (std::size_t j = 0; j < k_grid; ++j) {
                const cplx   h  = response(a, n, g.f[j], dh.data());
                const double w2 = g.weight[j] * g.weight[j];
                for (std::size_t r = 0; r < n; ++r) {
                    jtr[r] += w2 * (dh[r].re * h.re + dh[r].im * h.im);
                    for (std::size_t c = 0; c <= r; ++c) {
                        jtj[r][c] += w2 * (dh[r].re * dh[c].re + dh[r].im * dh[c].im);
                    }
                }
            }
            bool moved = false;
            for (int attempt = 0; attempt < 12 && !moved; ++attempt) {
                std::array<std::array<double, k_max>, k_max> m = jtj;
                std::array<double, k_max>                    b{};
                for (std::size_t r = 0; r < n; ++r) {
                    m[r][r] = jtj[r][r] * (1.0 + lambda);
                    b[r]    = -jtr[r];
                }
                std::array<double, k_max> trial{};
                if (solve(m, b, n)) {
                    for (std::size_t r = 0; r < n; ++r) {
                        const double v = a[r] + b[r];
                        trial[r]       = v < k_low ? k_low : (v > k_high ? k_high : v);
                    }
                    const double next = cost(trial.data(), n, g);
                    if (next < current) {
                        for (std::size_t r = 0; r < n; ++r) {
                            a[r] = trial[r];
                        }
                        current = next;
                        lambda  = lambda / 3.0;
                        moved   = true;
                    }
                }
                if (!moved) {
                    lambda = lambda * 4.0;
                }
            }
            if (!moved) {
                return;
            }
        }
    }

    double decibels(double magnitude) noexcept {
        return 20.0 * cx::log(magnitude) / cx::k_ln10;
    }

    struct design {
        std::size_t               n = 0;
        std::array<double, k_max> a{}; // path after path
        double                    stopband_db = 0.0;
        double                    delay_dc    = 0.0; // a decimator's output frames
        double                    stray       = 0.0; // the same
        double                    largest     = 0.0; // the largest coefficient: a pole's radius in z^3
        bool                      inside      = true; // every coefficient strictly within its bounds
    };

    /// The group delay of H at f, in samples of the higher rate, by a centred difference of phase.
    double group_delay(const double* a, std::size_t n, double f) noexcept {
        const double step = 1.0e-6;
        const cplx   hi   = response(a, n, f + step, nullptr);
        const cplx   lo   = response(a, n, f - step, nullptr);
        const cplx   q    = mul(hi, {lo.re, -lo.im}); // its argument is the phase's change
        return -cx::atan_pi(q.im / q.re) / (4.0 * step);
    }

    /// The design of n coefficients for the passband edge f_pass of the higher rate.
    design make(std::size_t n, double f_pass) noexcept {
        design      d{};
        const auto  split   = split_of(n);
        const auto  offsets = offsets_of(split);
        const double lo     = 1.0 / 3.0 - f_pass;
        const double hi     = 1.0 / 3.0 + f_pass;
        grid         g{};
        for (std::size_t j = 0; j < k_grid; ++j) {
            const double u = 0.5 * (1.0 - cx::cos_pi(static_cast<double>(j) / static_cast<double>(k_grid - 1)));
            g.f[j]         = lo + (hi - lo) * u;
            g.weight[j]    = 1.0;
        }
        // The start: ascending, dealt in turn.
        std::array<double, k_max> a{};
        for (std::size_t i = 0; i < n; ++i) {
            const double t = static_cast<double>(i + 1) / static_cast<double>(n + 1);
            const double s = cx::sin_pi(0.5 * t);
            a[offsets[i % k_paths] + i / k_paths] = s * s * (1.0 - 0.3 * (1.0 - t));
        }
        double                    best = 2.0;
        std::array<double, k_max> kept = a;
        for (int pass = 0; pass < k_lawson; ++pass) {
            least_squares(a.data(), n, g);
            std::array<double, k_grid> magnitude{};
            double                     peak = 0.0;
            for (std::size_t j = 0; j < k_grid; ++j) {
                const cplx h = response(a.data(), n, g.f[j], nullptr);
                magnitude[j] = cx::sqrt(h.re * h.re + h.im * h.im);
                peak         = magnitude[j] > peak ? magnitude[j] : peak;
            }
            if (peak < best) {
                best = peak;
                kept = a;
            }
            double top = 0.0;
            for (std::size_t j = 0; j < k_grid; ++j) {
                g.weight[j] = g.weight[j] * (magnitude[j] / peak + 1.0e-3);
                top         = g.weight[j] > top ? g.weight[j] : top;
            }
            for (std::size_t j = 0; j < k_grid; ++j) {
                g.weight[j] = g.weight[j] / top;
            }
        }
        d.n = n;
        d.a = kept;
        double peak = 0.0;
        for (std::size_t j = 0; j < k_fine; ++j) {
            const double f = lo + (hi - lo) * static_cast<double>(j) / static_cast<double>(k_fine - 1);
            const cplx   h = response(kept.data(), n, f, nullptr);
            const double m = h.re * h.re + h.im * h.im;
            peak           = m > peak ? m : peak;
        }
        d.stopband_db = decibels(cx::sqrt(peak));
        d.delay_dc    = group_delay(kept.data(), n, 0.0) / 3.0;
        for (int s = 1; s <= k_delay_steps; ++s) {
            const double f   = f_pass * static_cast<double>(s) / static_cast<double>(k_delay_steps);
            const double dev = cx::abs(group_delay(kept.data(), n, f) / 3.0 - d.delay_dc);
            d.stray          = dev > d.stray ? dev : d.stray;
        }
        for (std::size_t i = 0; i < n; ++i) {
            d.largest = kept[i] > d.largest ? kept[i] : d.largest;
            d.inside  = d.inside && kept[i] > 2.0 * k_low && kept[i] < 1.0 - 2.0 * (1.0 - k_high);
        }
        return d;
    }

    struct spec {
        int         stop_db;
        int         pass_num;
        int         pass_den;
        const char* profile;
    };

    constexpr spec k_specs[] = {
        {70, 1, 3, "super_economy"}, {70, 3, 8, "economy"}, {70, 19, 48, "balanced"}, {120, 5, 12, "transparent"}};
    constexpr int k_divisors[] = {1, 2, 4, 8};

} // namespace


int main(int argc, char** argv) {
    const bool json = argc == 2 && std::strcmp(argv[1], "--json") == 0;
    if (json) {
        std::printf("[\n");
    }
    bool first = true;
    for (const spec& s : k_specs) {
        for (const int divisor : k_divisors) {
            const double f_pass = static_cast<double>(s.pass_num) / static_cast<double>(s.pass_den)
                                  / static_cast<double>(divisor) / 3.0;
            design found{};
            design before{};
            for (std::size_t n = 2; n <= k_max; ++n) {
                const design d = make(n, f_pass);
                if (d.stopband_db <= -(static_cast<double>(s.stop_db) + k_margin_db)) {
                    found = d;
                    break;
                }
                before = d;
            }
            if (found.n == 0) {
                std::printf("%s %d: no design of up to %zu coefficients\n", s.profile, divisor, k_max);
                return 1;
            }
            const auto split = split_of(found.n);
            if (json) {
                std::printf("%s {\"profile\": \"%s\", \"divisor\": %d, \"split\": [%zu, %zu, %zu], \"stopband_db\": %.17g, "
                            "\"before_db\": %.17g, \"coefficients\": [",
                            first ? "" : ",\n", s.profile, divisor, split[0], split[1], split[2], found.stopband_db,
                            before.stopband_db);
                for (std::size_t i = 0; i < found.n; ++i) {
                    std::printf("%s%.17g", i == 0 ? "" : ", ", found.a[i]);
                }
                std::printf("]}");
                first = false;
            }
            else {
                std::printf("%-13s d=%d  n=%2zu (%zu, %zu, %zu)  stopband %a (%.2f dB)  one fewer %.2f dB  delay at DC %a "
                            "(%.3f)  stray %a (%.3f)  largest %.5f  %s\n",
                            s.profile, divisor, found.n, split[0], split[1], split[2], found.stopband_db,
                            found.stopband_db, before.n == 0 ? 0.0 : before.stopband_db, found.delay_dc, found.delay_dc,
                            found.stray, found.stray, found.largest, found.inside ? "inside (0, 1)" : "AT A BOUND");
                for (std::size_t i = 0; i < found.n; ++i) {
                    std::printf("    %a\n", found.a[i]);
                }
            }
        }
    }
    if (json) {
        std::printf("\n]\n");
    }
    return 0;
}
