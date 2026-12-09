// The revised design's transform measured (docs/design/fft_lengths.md as revised after the audit of
// 2026-12-07): its modules, its constants, the transpose's cycles, the transform in place against
// the audited order through a scratch, its floor over white noise and over tones in both radix-5
// forms beside the powers of two, its time, and a mode for counting its instructions.
//
//     docs/sketches/fft_lengths/measure.sh modules | constants | cycles | sizes | inplace | floor | inplace_speed
//     docs/sketches/fft_lengths/measure.sh counts | stack | form   (the last three build their own)
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is: nothing in the library is built from it.

#include <quadmath.h>

#include <algorithm>
#include <chrono>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <random>
#include <vector>

#include "inplace.h"

namespace {

namespace cd = catenae::detail;
template <typename T>
using srdif = cd::srdif<T>;
template <typename T>
using cx = catenae::complex<T>;
using sketch::cycle_count;
using sketch::fill_inplace;
using sketch::inplace_table_size;
using sketch::split;

bool power_of_two(std::size_t n) {
    return (n & (n - 1u)) == 0u;
}

/// Every length of the set from lo to hi: N = 2^k f, f in {1, 3, 5, 15}, N a multiple of 8 (4 at f = 1).
std::vector<std::size_t> the_set(std::size_t lo, std::size_t hi, bool with_powers, bool with_new = true) {
    std::vector<std::size_t> v;
    for (std::size_t f : {1u, 3u, 5u, 15u}) {
        if ((f == 1u && !with_powers) || (f != 1u && !with_new)) {
            continue;
        }
        for (std::size_t n = f == 1u ? 4u : 8u * f; n <= hi; n *= 2u) {
            if (n >= lo) {
                v.push_back(n);
            }
        }
    }
    std::sort(v.begin(), v.end());
    return v;
}

// ---- the engines over their tables ----------------------------------------------------------

/// The revised engine at a new length, or the library's at a power of two.
template <typename T, bool Singleton = false>
struct engine {
    std::size_t    n;
    std::vector<T> table;

    explicit engine(std::size_t len) : n(len) {
        if (power_of_two(n)) {
            table.resize(srdif<T>::table_size(n));
            srdif<T>::fill_tables(table.data(), n);
        }
        else {
            table.resize(inplace_table_size(n, Singleton));
            fill_inplace(table.data(), n, Singleton);
        }
    }

    void forward(cx<T>* a) const {
        if (power_of_two(n)) {
            srdif<T>::forward(table.data(), n, a);
        }
        else {
            sketch::inplace_engine<T, Singleton>::forward(table.data(), n, a);
        }
    }

    int inverse(cx<T>* a) const {
        if (power_of_two(n)) {
            srdif<T>::inverse(table.data(), n, a);
            return 1;
        }
        return sketch::inplace_engine<T, Singleton>::inverse(table.data(), n, a);
    }

    void forward_scratch(cx<T>* a, cx<T>* s) const {
        sketch::inplace_engine<T, Singleton>::forward_scratch(table.data(), n, a, s);
    }
};

// ---- the reference ----------------------------------------------------------------------------

using quad = __float128;

struct qcx {
    quad re;
    quad im;
};

/// The DFT of x (complex, length n, stride) into out, exp(-i), by a recursive mixed radix in
/// __float128; w[j] = exp(-2 pi i j / N0) and n divides N0 with step = N0 / n.
void quad_fft(const qcx* x, std::size_t n, std::size_t stride, qcx* out, const std::vector<qcx>& w, std::size_t step) {
    if (n == 1u) {
        out[0] = x[0];
        return;
    }
    const std::size_t p = n % 2u == 0u ? 2u : (n % 3u == 0u ? 3u : 5u);
    const std::size_t m = n / p;
    std::vector<qcx>  sub(n);
    for (std::size_t r = 0u; r < p; ++r) {
        quad_fft(x + r * stride, m, stride * p, sub.data() + r * m, w, step * p);
    }
    for (std::size_t k = 0u; k < n; ++k) {
        quad re = 0, im = 0;
        for (std::size_t r = 0u; r < p; ++r) {
            const qcx a = sub[r * m + k % m];
            const qcx t = w[((r * k) % n) * step];
            re += a.re * t.re - a.im * t.im;
            im += a.re * t.im + a.im * t.re;
        }
        out[k] = {re, im};
    }
}

std::vector<qcx> unit_roots(std::size_t n) {
    std::vector<qcx> w(n);
    for (std::size_t j = 0u; j < n; ++j) {
        const quad t = 2 * M_PIq * static_cast<quad>(j) / static_cast<quad>(n);
        w[j]         = {cosq(t), -sinq(t)};
    }
    return w;
}

/// The N/2 + 1 bins of the real values x, in __float128.
std::vector<qcx> reference(const std::vector<quad>& x, const std::vector<qcx>& w) {
    const std::size_t n = x.size();
    std::vector<qcx>  in(n), out(n);
    for (std::size_t i = 0u; i < n; ++i) {
        in[i] = {x[i], 0};
    }
    quad_fft(in.data(), n, 1u, out.data(), w, 1u);
    out.resize(n / 2u + 1u);
    return out;
}

/// rms = ||X - X*|| / ||X*|| over the N/2 + 1 bins.
template <typename T>
double rms_error(const std::vector<cx<T>>& a, const std::vector<qcx>& ref) {
    quad num = 0, den = 0;
    for (std::size_t k = 0u; k < ref.size(); ++k) {
        const quad dr = static_cast<quad>(a[k].re) - ref[k].re;
        const quad di = static_cast<quad>(a[k].im) - ref[k].im;
        num += dr * dr + di * di;
        den += ref[k].re * ref[k].re + ref[k].im * ref[k].im;
    }
    return static_cast<double>(sqrtq(num / den));
}

// ---- modules --------------------------------------------------------------------------------

/// The 15-point column, in place and in order, against a direct DFT in __float128; and a
/// constant through every module and every new length's forward.
void modules() {
    std::mt19937_64                        rng(11u);
    std::uniform_real_distribution<double> d(-1.0, 1.0);
    for (std::size_t f : {3u, 5u, 15u}) {
        double worst[2] = {0.0, 0.0};
        for (int sense = 0; sense < 2; ++sense) {
            for (int trial = 0; trial < 1000; ++trial) {
                cx<double> v[15];
                qcx        x[15];
                for (std::size_t i = 0u; i < f; ++i) {
                    v[i] = {d(rng), d(rng)};
                    x[i] = {v[i].re, v[i].im};
                }
                // The constants at a length of this f, rounded to double.
                const std::size_t   n = 8u * f * 4u;
                std::vector<double> t(inplace_table_size(n));
                fill_inplace(t.data(), n);
                using e     = sketch::inplace_engine<double>;
                const auto c = e::read_constants(t.data(), n);
                if (sense == 0) {
                    e::column<+1>(v, v, 1u, f, c);
                }
                else {
                    e::column<-1>(v, v, 1u, f, c);
                }
                for (std::size_t k = 0u; k < f; ++k) {
                    quad re = 0, im = 0;
                    for (std::size_t j = 0u; j < f; ++j) {
                        const quad th = (sense == 0 ? 2 : -2) * M_PIq * static_cast<quad>(j * k % f) / static_cast<quad>(f);
                        re += x[j].re * cosq(th) - x[j].im * sinq(th);
                        im += x[j].re * sinq(th) + x[j].im * cosq(th);
                    }
                    const double err = static_cast<double>(sqrtq((static_cast<quad>(v[k].re) - re) * (static_cast<quad>(v[k].re) - re)
                                                                 + (static_cast<quad>(v[k].im) - im) * (static_cast<quad>(v[k].im) - im)));
                    worst[sense]     = std::max(worst[sense], err);
                }
            }
        }
        std::printf("modules: f = %2zu in place and in order against a __float128 DFT, 1000 random columns each sense:"
                    " largest error %.3g (exp(+i)), %.3g (exp(-i))\n",
                    f, worst[0], worst[1]);
    }
    // A constant: every bin but DC is 0 at every power of two; at the new lengths, by the radix-5 form.
    for (bool singleton : {false, true}) {
        double      worst_f = 0.0, worst_d = 0.0;
        std::size_t exact_f = 0u, exact_d = 0u, count = 0u;
        double      at160 = 0.0, at960 = 0.0;
        for (std::size_t n : the_set(24u, 65536u, false)) {
            auto run = [&](auto tag, double& worst, std::size_t& exact) {
                using T = decltype(tag);
                std::vector<cx<T>> a(n / 2u + 1u, cx<T>{T(0.5), T(0.5)});
                a[n / 2u] = {T(0), T(0)};
                double off = 0.0;
                if (singleton) {
                    engine<T, true>(n).forward(a.data());
                }
                else {
                    engine<T, false>(n).forward(a.data());
                }
                for (std::size_t k = 1u; k <= n / 2u; ++k) {
                    off = std::max(off, std::hypot(static_cast<double>(a[k].re), static_cast<double>(a[k].im)));
                }
                const double rel = off / std::fabs(static_cast<double>(a[0].re));
                worst            = std::max(worst, rel);
                exact += rel == 0.0 ? 1u : 0u;
                return rel;
            };
            const double rf = run(float{}, worst_f, exact_f);
            run(double{}, worst_d, exact_d);
            if (n == 160u) {
                at160 = rf;
            }
            if (n == 960u) {
                at960 = rf;
            }
            ++count;
        }
        std::printf("modules: a constant through the forward, %s form, every new length to 65536 (%zu): every other bin 0 "
                    "at %zu in float and %zu in double; the largest other bin to DC %.3g in float, %.3g in double "
                    "(float at 160: %.3g, at 960: %.3g)\n",
                    singleton ? "Singleton's" : "the -1/4", count, exact_f, exact_d, worst_f, worst_d, at160, at960);
    }
}

// ---- constants ------------------------------------------------------------------------------

template <typename T>
T nearest(quad v) {
    return static_cast<T>(v); // __float128 to float or double rounds to nearest, ties to even
}

void constants() {
    const quad  s3 = sqrtq(3) / 2, k = sqrtq(5) / 4, s1 = sinq(2 * M_PIq / 5), s2 = sinq(4 * M_PIq / 5);
    std::size_t lengths = 0u, wrong = 0u;
    for (std::size_t n : the_set(24u, 1u << 20u, false)) {
        const auto          f = split(n).f;
        std::vector<float>  a(inplace_table_size(n));
        std::vector<double> b(inplace_table_size(n));
        fill_inplace(a.data(), n);
        fill_inplace(b.data(), n);
        const float*  ka = a.data() + n / 2u;
        const double* kb = b.data() + n / 2u;
        if (f % 3u == 0u) {
            wrong += ka[0] != nearest<float>(s3);
            wrong += kb[0] != nearest<double>(s3);
        }
        if (f % 5u == 0u) {
            wrong += ka[1] != nearest<float>(k);
            wrong += kb[1] != nearest<double>(k);
            wrong += ka[2] != nearest<float>(s1);
            wrong += kb[2] != nearest<double>(s1);
            wrong += ka[3] != nearest<float>(s2);
            wrong += kb[3] != nearest<double>(s2);
        }
        ++lengths;
    }
    std::printf("constants: sin 2pi/3, sqrt 5 / 4, sin 2pi/5 and sin 4pi/5 from the trigonometry on each grid, "
                "every new length to 2^20 (%zu), float and double: %zu not correctly rounded\n",
                lengths, wrong);
    std::printf("constants: sqrt 5 / 4 is %a in double, %a in float\n", nearest<double>(k),
                static_cast<double>(nearest<float>(k)));
}

// ---- cycles ---------------------------------------------------------------------------------

void cycles() {
    std::size_t most = 0u, total = 0u, most_at = 0u, lengths = 0u;
    std::size_t most_all = 0u, most_all_at = 0u;
    double      worst_steps = 0.0;
    std::size_t worst_steps_at = 0u, mismatched = 0u;
    for (std::size_t n : the_set(24u, 1u << 20u, false)) {
        const auto        f = split(n).f;
        const std::size_t m = n / 2u;
        // The test the table's fill uses, with the steps it takes.
        std::size_t count = 0u, steps = 0u;
        for (std::size_t i = 1u; i + 1u < m; ++i) {
            count += sketch::leads(i, f, sketch::log2_l(n), steps) ? 1u : 0u;
        }
        // Brute force: the cycles longer than one.
        std::vector<char> seen(m, 0);
        std::size_t       brute = 0u;
        for (std::size_t i = 1u; i + 1u < m; ++i) {
            if (seen[i] != 0) {
                continue;
            }
            std::size_t j = i, len = 0u;
            do {
                seen[j] = 1;
                j       = sketch::moved_to(j, f, sketch::log2_l(n));
                ++len;
            } while (j != i);
            brute += len > 1u ? 1u : 0u;
        }
        mismatched += count != brute ? 1u : 0u;
        if (n <= 65536u) {
            if (count > most) {
                most    = count;
                most_at = n;
            }
            total += count;
            ++lengths;
        }
        if (count > most_all) {
            most_all    = count;
            most_all_at = n;
        }
        const double per = static_cast<double>(steps) / static_cast<double>(m);
        if (per > worst_steps) {
            worst_steps    = per;
            worst_steps_at = n;
        }
        if (n == 480u || n == 960u || n == 160u || n == 320u || n == 1920u || n == 7680u || n == 15360u) {
            std::printf("cycles: N = %6zu, f = %2" PRIu64 ": %3zu leaders, %zu values of T; finding them takes %zu steps"
                        " (%.1f per value of M)\n",
                        n, static_cast<std::uint64_t>(f), count, count, steps, per);
        }
    }
    std::printf("cycles: the leaders by the test against brute force, every new length to 2^20: %zu differ\n", mismatched);
    std::printf("cycles: to 65536 (%zu lengths): at most %zu leaders (at %zu), %zu in all; to 2^20, at most %zu (at %zu)\n",
                lengths, most, most_at, total, most_all, most_all_at);
    std::printf("cycles: finding them takes at most %.1f steps per value of M (at %zu)\n", worst_steps, worst_steps_at);
    // The transpose in place against the gather, on index values.
    std::size_t wrong = 0u, checked = 0u;
    for (std::size_t n : the_set(24u, 65536u, false)) {
        const auto          f = split(n).f;
        const std::size_t   m = n / 2u, l = m / f;
        std::vector<double> t(inplace_table_size(n));
        fill_inplace(t.data(), n);
        std::vector<cx<double>> a(n / 2u + 1u), g(n / 2u + 1u);
        for (std::size_t i = 0u; i < m; ++i) {
            a[i] = {static_cast<double>(i), 0.0};
        }
        for (std::size_t k1 = 0u; k1 < f; ++k1) {
            for (std::size_t k2 = 0u; k2 < l; ++k2) {
                g[k1 + f * k2] = a[l * k1 + k2];
            }
        }
        sketch::inplace_engine<double>::transpose(t.data(), n, a.data());
        for (std::size_t i = 0u; i < m; ++i) {
            wrong += a[i].re != g[i].re ? 1u : 0u;
        }
        ++checked;
    }
    std::printf("cycles: the transpose in place against the gather, every new length to 65536 (%zu): %zu values differ\n",
                checked, wrong);
}

// ---- sizes ----------------------------------------------------------------------------------

void sizes() {
    std::size_t total = 0u, audited = 0u, leaders = 0u, lengths = 0u, most = 0u, most_at = 0u;
    for (std::size_t n : the_set(24u, 16384u, false)) {
        total += inplace_table_size(n);
        audited += sketch::mixed_table_size(n);
        leaders += cycle_count(n);
        if (cycle_count(n) > most) {
            most    = cycle_count(n);
            most_at = n;
        }
        ++lengths;
    }
    std::size_t powers = 0u;
    for (std::size_t n = 4u; n <= 65536u; n *= 2u) {
        powers += srdif<float>::table_size(n);
    }
    std::printf("sizes: the new lengths to 16384 (%zu): %zu values of T a format (the audited layout's %zu), of which "
                "%zu are cycle leaders and %zu their counts; the powers of two 4 to 65536 hold %zu\n",
                lengths, total, audited, leaders, lengths, powers);
    std::printf("sizes: the most leaders at a constant length: %zu, at %zu\n", most, most_at);
    std::printf("sizes: values of T at N:");
    for (std::size_t n : {120u, 128u, 160u, 256u, 320u, 512u, 480u, 960u, 1024u, 1920u, 2048u}) {
        std::printf(" %zu: %zu", n, power_of_two(n) ? srdif<float>::table_size(n) : inplace_table_size(n));
    }
    std::printf("\n");
}

// ---- inplace --------------------------------------------------------------------------------

template <typename T>
std::vector<cx<T>> noise_frame(std::size_t n, unsigned seed) {
    std::mt19937_64                        rng(seed);
    std::uniform_real_distribution<double> d(-1.0, 1.0);
    std::vector<cx<T>>                     a(n / 2u + 1u);
    for (std::size_t i = 0u; i < n / 2u; ++i) {
        const double re = d(rng);
        const double im = d(rng);
        a[i]            = {static_cast<T>(re), static_cast<T>(im)};
    }
    return a;
}

void inplace() {
    std::size_t differ = 0u, lengths = 0u, trip_wrong = 0u;
    double      trip_f = 0.0, trip_d = 0.0;
    for (std::size_t n : the_set(24u, 65536u, false)) {
        auto run = [&](auto tag, double& trip) {
            using T          = decltype(tag);
            const engine<T> e(n);
            auto            a = noise_frame<T>(n, 3u);
            auto            b = a;
            auto            x = a;
            std::vector<cx<T>> s(n / 2u);
            e.forward(a.data());
            e.forward_scratch(b.data(), s.data());
            differ += std::memcmp(a.data(), b.data(), a.size() * sizeof(cx<T>)) != 0 ? 1u : 0u;
            const int ex = e.inverse(a.data());
            trip_wrong += ex != 1 ? 1u : 0u;
            const T back = T(2) / static_cast<T>(n);
            for (std::size_t i = 0u; i < n / 2u; ++i) {
                trip = std::max(trip, std::fabs(static_cast<double>(a[i].re * back - x[i].re)));
                trip = std::max(trip, std::fabs(static_cast<double>(a[i].im * back - x[i].im)));
            }
        };
        run(float{}, trip_f);
        run(double{}, trip_d);
        ++lengths;
    }
    std::printf("inplace: the forward in place against the pass into a scratch and the gather, every new length to 65536 "
                "(%zu), float and double: %zu differ in any bit\n",
                lengths, differ);
    std::printf("inplace: the inverse returns 1 at every one (%zu do not); the round trip of noise in [-1, 1) within %.3g "
                "in float, %.3g in double\n",
                trip_wrong, trip_f, trip_d);
}

// ---- floor ----------------------------------------------------------------------------------

struct floor_row {
    std::size_t n;
    double      noise[2][2]; // [format][form]
    double      tone[2][2];
};

/// The worst rms error over three seeds of white noise and over the tones, each format's input
/// rounded to the format and the reference the DFT of those values.
template <typename T, bool Singleton>
void floor_of(std::size_t n, const std::vector<qcx>& w, unsigned tones, unsigned base, double& noise, double& tone) {
    const engine<T, Singleton> e(n);
    std::vector<quad>          x(n);
    std::vector<cx<T>>         a(n / 2u + 1u);
    auto                       one = [&](const std::vector<double>& v) {
        for (std::size_t i = 0u; i < n; ++i) {
            x[i] = static_cast<quad>(static_cast<T>(v[i]));
        }
        for (std::size_t i = 0u; i < n / 2u; ++i) {
            a[i] = {static_cast<T>(v[2u * i]), static_cast<T>(v[2u * i + 1u])};
        }
        a[n / 2u] = {T(0), T(0)};
        e.forward(a.data());
        return rms_error<T>(a, reference(x, w));
    };
    std::vector<double> v(n);
    for (unsigned seed = 1u; seed <= 3u; ++seed) {
        std::mt19937_64                        rng(seed);
        std::uniform_real_distribution<double> d(-1.0, 1.0);
        for (auto& s : v) {
            s = d(rng);
        }
        noise = std::max(noise, one(v));
    }
    std::mt19937_64                        rng(base + n);
    std::uniform_real_distribution<double> u(0.0, 1.0);
    for (unsigned t = 0u; t < tones; ++t) {
        const double nu  = u(rng) * static_cast<double>(n / 2u); // cycles in the segment
        const double phi = u(rng) * 2.0 * M_PI;
        for (std::size_t i = 0u; i < n; ++i) {
            v[i] = std::cos(2.0 * M_PI * nu * static_cast<double>(i) / static_cast<double>(n) + phi);
        }
        tone = std::max(tone, one(v));
    }
}

void floor_section(unsigned tones, unsigned base) {
    // The reference itself against a direct DFT at three lengths.
    for (std::size_t n : {96u, 120u, 160u}) {
        const auto        w = unit_roots(n);
        std::vector<quad> x(n);
        std::mt19937_64   rng(5u);
        std::uniform_real_distribution<double> d(-1.0, 1.0);
        for (auto& s : x) {
            s = d(rng);
        }
        const auto r     = reference(x, w);
        double     worst = 0.0;
        for (std::size_t k = 0u; k <= n / 2u; ++k) {
            quad re = 0, im = 0;
            for (std::size_t j = 0u; j < n; ++j) {
                re += x[j] * w[(j * k) % n].re;
                im += x[j] * w[(j * k) % n].im;
            }
            worst = std::max(worst, static_cast<double>(fabsq(re - r[k].re) + fabsq(im - r[k].im)));
        }
        std::printf("floor: the __float128 reference against a direct DFT at %zu: within %.3g\n", n, worst);
    }
    std::vector<std::size_t> lengths = the_set(16u, 8192u, true);
    std::vector<floor_row>   rows(lengths.size());
#pragma omp parallel for schedule(dynamic)
    for (std::size_t i = 0u; i < lengths.size(); ++i) {
        const std::size_t n = lengths[i];
        const auto        w = unit_roots(n);
        floor_row         r{n, {{0, 0}, {0, 0}}, {{0, 0}, {0, 0}}};
        floor_of<float, false>(n, w, tones, base, r.noise[0][0], r.tone[0][0]);
        floor_of<double, false>(n, w, tones, base, r.noise[1][0], r.tone[1][0]);
        if (!power_of_two(n) && split(n).f % 5u == 0u) {
            floor_of<float, true>(n, w, tones, base, r.noise[0][1], r.tone[0][1]);
            floor_of<double, true>(n, w, tones, base, r.noise[1][1], r.tone[1][1]);
        }
        rows[i] = r;
    }
    std::printf("floor: rms = ||X - X*|| / ||X*||, X* the DFT of the input as rounded to the format; the worst of three "
                "seeds of white noise in [-1, 1) and of %u tones (a random frequency and phase each, generator seeded "
                "%u + N); f = 5 and 15 in the -1/4 form and, after the bar, Singleton's\n",
                tones, base);
    std::printf("%6s %3s | %9s %9s | %9s %9s || %9s %9s | %9s %9s\n", "N", "f", "float", "tones", "double", "tones",
                "S float", "tones", "S double", "tones");
    double pow_worst[2] = {0, 0}, new_worst[2] = {0, 0}, sing_worst[2] = {0, 0}, pow_noise[2] = {0, 0};
    double new_noise[2] = {0, 0}, five_worst[2] = {0, 0};
    for (const auto& r : rows) {
        const auto f = split(r.n).f;
        std::printf("%6zu %3" PRIu64 " | %9.3g %9.3g | %9.3g %9.3g", r.n, static_cast<std::uint64_t>(f), r.noise[0][0],
                    r.tone[0][0], r.noise[1][0], r.tone[1][0]);
        if (f % 5u == 0u) {
            std::printf(" || %9.3g %9.3g | %9.3g %9.3g", r.noise[0][1], r.tone[0][1], r.noise[1][1], r.tone[1][1]);
        }
        std::printf("\n");
        for (int fmt = 0; fmt < 2; ++fmt) {
            const double worst = std::max(r.noise[fmt][0], r.tone[fmt][0]);
            if (f == 1u) {
                pow_worst[fmt] = std::max(pow_worst[fmt], worst);
                pow_noise[fmt] = std::max(pow_noise[fmt], r.noise[fmt][0]);
            }
            else {
                new_worst[fmt] = std::max(new_worst[fmt], worst);
                new_noise[fmt] = std::max(new_noise[fmt], r.noise[fmt][0]);
                if (f % 5u == 0u) {
                    sing_worst[fmt] = std::max(sing_worst[fmt], std::max(r.noise[fmt][1], r.tone[fmt][1]));
                    five_worst[fmt] = std::max(five_worst[fmt], worst);
                }
            }
        }
    }
    std::printf("floor: the worst over noise and tones, float | double: the powers of two 16 to 8192 %.3g | %.3g; "
                "the new lengths 24 to 7680, the -1/4 form %.3g | %.3g; f = 5 and 15 in Singleton's form %.3g | %.3g\n",
                pow_worst[0], pow_worst[1], new_worst[0], new_worst[1], sing_worst[0], sing_worst[1]);
    std::printf("floor: f = 5 and 15 alone (the lengths with a radix-5 module), float | double: the -1/4 form %.3g | %.3g, "
                "Singleton's %.3g | %.3g\n",
                five_worst[0], five_worst[1], sing_worst[0], sing_worst[1]);
    std::printf("floor: over noise alone, float | double: the powers of two %.3g | %.3g; the new lengths %.3g | %.3g\n",
                pow_noise[0], pow_noise[1], new_noise[0], new_noise[1]);
}

// ---- inplace_speed --------------------------------------------------------------------------

template <typename T, typename F>
double time_ns(std::size_t n, F&& transform) {
    auto                     in = noise_frame<T>(n, 7u);
    std::vector<cx<T>>       a(in.size());
    const std::size_t        reps = std::max<std::size_t>(1u, (std::size_t{1} << 22u) / n);
    std::vector<double>      runs;
    for (int r = 0; r < 21; ++r) {
        const auto t0 = std::chrono::steady_clock::now();
        for (std::size_t i = 0u; i < reps; ++i) {
            std::copy(in.begin(), in.end(), a.begin());
            transform(a.data());
        }
        const auto t1 = std::chrono::steady_clock::now();
        runs.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count() / static_cast<double>(reps));
    }
    std::sort(runs.begin(), runs.end());
    return runs.front();
}

std::size_t power_above(std::size_t n) {
    std::size_t p = 1u;
    while (p < n) {
        p *= 2u;
    }
    return p;
}

template <typename T>
void speed_rows(const char* name) {
    std::printf("inplace_speed %s: ns per forward, the fastest of 21 batches; per N log2 N against the power of two above\n",
                name);
    std::printf("  %6s %10s %10s %10s | %6s %6s\n", "N", "in place", "scratch", "pow2 above", "ratio", "scr.");
    for (std::size_t n : {120u, 240u, 480u, 960u, 1920u, 3840u, 7680u}) {
        const engine<T>    e(n);
        const engine<T>    p(power_above(n));
        std::vector<cx<T>> s(n / 2u);
        const double       ti = time_ns<T>(n, [&](cx<T>* a) { e.forward(a); });
        const double       ts = time_ns<T>(n, [&](cx<T>* a) { e.forward_scratch(a, s.data()); });
        const double       tp = time_ns<T>(p.n, [&](cx<T>* a) { p.forward(a); });
        const double       nl = static_cast<double>(n) * std::log2(static_cast<double>(n));
        const double       pl = static_cast<double>(p.n) * std::log2(static_cast<double>(p.n));
        std::printf("  %6zu %10.1f %10.1f %10.1f | %6.2f %6.2f\n", n, ti, ts, tp, (ti / nl) / (tp / pl),
                    (ts / nl) / (tp / pl));
    }
}

// ---- count ----------------------------------------------------------------------------------

/// Runs reps forwards of one engine at n, for callgrind: count reps = 1 and reps = 101 and take
/// the difference over 100.
template <typename T>
int count(const char* variant, std::size_t n, std::size_t reps) {
    const engine<T>    e(n);
    auto               a = noise_frame<T>(n, 9u);
    std::vector<cx<T>> s(n / 2u);
    const bool         scratch = std::strcmp(variant, "scratch") == 0;
    for (std::size_t r = 0u; r < reps; ++r) {
        if (scratch) {
            e.forward_scratch(a.data(), s.data());
        }
        else {
            e.forward(a.data());
        }
    }
    return a[1].re > T(1e30) ? 1 : 0;
}

} // namespace

int main(int argc, char** argv) {
    const char* section = argc > 1 ? argv[1] : "";
    const bool  all     = section[0] == '\0';
    if (std::strcmp(section, "count") == 0 && argc == 6) {
        const std::size_t n    = std::strtoull(argv[4], nullptr, 10);
        const std::size_t reps = std::strtoull(argv[5], nullptr, 10);
        return std::strcmp(argv[3], "double") == 0 ? count<double>(argv[2], n, reps) : count<float>(argv[2], n, reps);
    }
    if (all || std::strcmp(section, "modules") == 0) {
        modules();
    }
    if (all || std::strcmp(section, "constants") == 0) {
        constants();
    }
    if (all || std::strcmp(section, "cycles") == 0) {
        cycles();
    }
    if (all || std::strcmp(section, "sizes") == 0) {
        sizes();
    }
    if (all || std::strcmp(section, "inplace") == 0) {
        inplace();
    }
    if (all || std::strcmp(section, "floor") == 0) {
        floor_section(argc > 2 ? static_cast<unsigned>(std::atoi(argv[2])) : 900u,
                      argc > 3 ? static_cast<unsigned>(std::atoi(argv[3])) : 1000u);
    }
    if (all || std::strcmp(section, "inplace_speed") == 0) {
        speed_rows<float>("float");
        speed_rows<double>("double");
    }
    return 0;
}
