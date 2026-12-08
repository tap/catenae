// The design's mixed-radix transform, as a sketch (docs/design/fft_lengths.md, sections 4 and 5):
// at N = 2M, M = f L (f = 3, 5 or 15, L a power of two), a radix-f pass with its twiddles from the
// frame into a scratch of M values, the library's own split-radix kernel (src/fft_srdif.h) on each
// of the f blocks of L, a gather back into the frame in order, and the library's own real
// post-pass. Its sections print the lengths and their tables, the accuracy against a __float128
// DFT beside the power-of-two engine's, and the time of each.
//
//     docs/sketches/fft_lengths/measure.sh lengths | accuracy | speed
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
#include <cstring>
#include <initializer_list>
#include <random>
#include <vector>

#include "tables_any.h"

#if defined(SKETCH_POCKETFFT)
#include "pocketfft_hdronly.h"
#endif

namespace {

namespace cd = catenae::detail;
template <typename T>
using srdif = cd::srdif<T>;
template <typename T>
using cx = catenae::complex<T>;
using sketch::fill_mixed;
using sketch::fill_post_any;
using sketch::mixed_table_size;

// ---- the transform ----------------------------------------------------------------------------

template <typename T>
struct mixed {
    std::size_t    n, m, f, l, quarter;
    bool           stored;  // the radix-f twiddles stored (2 (f - 1) L more values), or read from post
    std::vector<T> table;   // the design's table (fill_mixed)
    std::vector<T> tw;      // stored: W_M^(n2 k1), k1 = 1 .. f - 1, in the exp(+i) sense
    const T*       sub = nullptr; // the split-radix kernel's view: sub + L is its twiddles
    T              s3{}, c1{}, s1{}, c2{}, s2{};

    explicit mixed(std::size_t len, bool store = false) : n(len), m(len / 2u), quarter(len / 4u), stored(store) {
        const sketch::split_length sl = sketch::split(n);
        f                             = sl.f;
        l                             = m / f;
        table.resize(mixed_table_size(n));
        fill_mixed(table.data(), n);
        const T* k = table.data() + n / 2u;
        s3         = k[0];
        c1         = k[1];
        s1         = k[2];
        c2         = k[3];
        s2         = k[4];
        sub        = k + 6 - l;
        if (stored) {
            tw.resize(2u * (f - 1u) * l);
            for (std::size_t n2 = 0u; n2 < l; ++n2) {
                for (std::size_t k1 = 1u; k1 < f; ++k1) {
                    const auto w                            = sketch::unit<T>(2u * n2 * k1 % n, n); // 2 pi n2 k1 / M
                    tw[2u * ((f - 1u) * n2 + k1 - 1u)]      = w.c;
                    tw[2u * ((f - 1u) * n2 + k1 - 1u) + 1u] = w.s;
                }
            }
        }
    }

    static cx<T> add(cx<T> a, cx<T> b) { return {a.re + b.re, a.im + b.im}; }
    static cx<T> sub_(cx<T> a, cx<T> b) { return {a.re - b.re, a.im - b.im}; }
    static cx<T> scale(T s, cx<T> a) { return {s * a.re, s * a.im}; }
    static cx<T> times_i(cx<T> a) { return {-a.im, a.re}; } // i a

    /// The 3-point DFT in the sense sigma (+1: exp(+i)).
    template <int Sigma>
    void dft3(cx<T>& x0, cx<T>& x1, cx<T>& x2) const {
        const cx<T> t1 = add(x1, x2);
        const cx<T> t2 = sub_(x1, x2);
        const cx<T> y0 = add(x0, t1);
        const cx<T> mm = sub_(x0, scale(T(0.5), t1));
        const cx<T> r  = times_i(scale(Sigma > 0 ? s3 : -s3, t2));
        x0             = y0;
        x1             = add(mm, r);
        x2             = sub_(mm, r);
    }

    /// The 5-point DFT in the sense sigma.
    template <int Sigma>
    void dft5(cx<T>& x0, cx<T>& x1, cx<T>& x2, cx<T>& x3, cx<T>& x4) const {
        const T     sa = Sigma > 0 ? s1 : -s1;
        const T     sb = Sigma > 0 ? s2 : -s2;
        const cx<T> t1 = add(x1, x4);
        const cx<T> t2 = add(x2, x3);
        const cx<T> t3 = sub_(x1, x4);
        const cx<T> t4 = sub_(x2, x3);
        const cx<T> y0 = add(x0, add(t1, t2));
        const cx<T> a1 = add(x0, add(scale(c1, t1), scale(c2, t2)));
        const cx<T> a2 = add(x0, add(scale(c2, t1), scale(c1, t2)));
        const cx<T> b1 = times_i(add(scale(sa, t3), scale(sb, t4)));
        const cx<T> b2 = times_i(sub_(scale(sb, t3), scale(sa, t4)));
        x0             = y0;
        x1             = add(a1, b1);
        x4             = sub_(a1, b1);
        x2             = add(a2, b2);
        x3             = sub_(a2, b2);
    }

    /// The f-point DFT of v in place; 15 as 3 x 5 by Good and Thomas's maps, no inner twiddles.
    template <int Sigma>
    void dft_f(cx<T>* v) const {
        if (f == 3u) {
            dft3<Sigma>(v[0], v[1], v[2]);
        }
        else if (f == 5u) {
            dft5<Sigma>(v[0], v[1], v[2], v[3], v[4]);
        }
        else { // 15: n = (5 n1 + 3 n2) mod 15 in, k = (10 k1 + 6 k2) mod 15 out
            cx<T> u[3][5];
            for (std::size_t n2 = 0u; n2 < 5u; ++n2) {
                cx<T> a = v[(3u * n2) % 15u], b = v[(5u + 3u * n2) % 15u], c = v[(10u + 3u * n2) % 15u];
                dft3<Sigma>(a, b, c);
                u[0][n2] = a;
                u[1][n2] = b;
                u[2][n2] = c;
            }
            for (std::size_t k1 = 0u; k1 < 3u; ++k1) {
                dft5<Sigma>(u[k1][0], u[k1][1], u[k1][2], u[k1][3], u[k1][4]);
                for (std::size_t k2 = 0u; k2 < 5u; ++k2) {
                    v[(10u * k1 + 6u * k2) % 15u] = u[k1][k2];
                }
            }
        }
    }

    /// The complex transform of length M in the sense sigma, from a (in order) to a (in order),
    /// through the scratch s of M values.
    template <bool Inverse>
    void complex_transform(cx<T>* a, cx<T>* s) const {
        constexpr int sigma = Inverse ? -1 : +1; // the split-radix kernel is exp(+i) forward
        cx<T>         v[15];
        for (std::size_t n2 = 0u; n2 < l; ++n2) {
            for (std::size_t n1 = 0u; n1 < f; ++n1) {
                v[n1] = a[l * n1 + n2];
            }
            dft_f<sigma>(v);
            s[n2] = v[0];
            if (stored) {
                const T* w = tw.data() + 2u * (f - 1u) * n2;
                for (std::size_t k1 = 1u; k1 < f; ++k1, w += 2) {
                    const T wr = w[0];
                    const T wi = Inverse ? -w[1] : w[1];
                    const T xr = v[k1].re;
                    const T xi = v[k1].im;
                    s[l * k1 + n2] = {xr * wr - xi * wi, xr * wi + xi * wr};
                }
                continue;
            }
            // W_M^(n2 k1) = W_N^(2 n2 k1): the angle walks by 2 n2 on the N grid, kept as
            // quarter turns q and a remainder r below N/4, read from the post table as
            // srdif::unit reads it (cos = 2 im_r, sin = 2 im_(N/4 - r)): the same bits as stored.
            const T*    post = table.data();
            std::size_t q = 0u, r = 0u;
            for (std::size_t k1 = 1u; k1 < f; ++k1) {
                r += 2u * n2;
                while (r >= quarter) {
                    r -= quarter;
                    ++q;
                }
                T c  = T(2) * post[2u * r + 1u];
                T sn = r == 0u ? T(0) : T(2) * post[2u * (quarter - r) + 1u];
                switch (q & 3u) {
                case 1u: { const T t0 = c; c = -sn; sn = t0; break; }
                case 2u: c = -c; sn = -sn; break;
                case 3u: { const T t0 = c; c = sn; sn = -t0; break; }
                default: break;
                }
                const T wi = Inverse ? -sn : sn;
                const T xr = v[k1].re;
                const T xi = v[k1].im;
                s[l * k1 + n2] = {xr * c - xi * wi, xr * wi + xi * c};
            }
        }
        for (std::size_t k1 = 0u; k1 < f; ++k1) {
            srdif<T>::template kernel<Inverse>(sub, 2u * l, s + l * k1, l);
            srdif<T>::permute(2u * l, s + l * k1);
        }
        for (std::size_t k1 = 0u; k1 < f; ++k1) {
            for (std::size_t k2 = 0u; k2 < l; ++k2) {
                a[k1 + f * k2] = s[l * k1 + k2];
            }
        }
    }

    void forward(cx<T>* a, cx<T>* s) const {
        complex_transform<false>(a, s);
        srdif<T>::template post_pass<false>(table.data(), n, a);
    }

    /// @return 1: the frame times 2 is N x, as the power-of-two engine's.
    int inverse(cx<T>* a, cx<T>* s) const {
        srdif<T>::template post_pass<true>(table.data(), n, a);
        complex_transform<true>(a, s);
        return 1;
    }
};

/// The library's own engine at a power of two, over its own tables.
template <typename T>
struct own {
    std::size_t    n;
    std::vector<T> tables;
    explicit own(std::size_t len) : n(len), tables(srdif<T>::table_size(len)) { srdif<T>::fill_tables(tables.data(), len); }
    void forward(cx<T>* a, cx<T>*) const { srdif<T>::forward(tables.data(), n, a); }
    int  inverse(cx<T>* a, cx<T>*) const {
        srdif<T>::inverse(tables.data(), n, a);
        return 1;
    }
};

bool power_of_two(std::size_t n) { return (n & (n - 1u)) == 0u; }

// ---- the reference ----------------------------------------------------------------------------

std::vector<double> signal(std::size_t n, unsigned seed) {
    std::mt19937_64                        rng(seed);
    std::uniform_real_distribution<double> d(-1.0, 1.0);
    std::vector<double>                    x(n);
    for (auto& v : x) {
        v = d(rng);
    }
    return x;
}

/// X[k] = sum x[n] exp(-i 2 pi k n / N), k = 0 .. N/2, in __float128.
std::vector<std::pair<__float128, __float128>> dft(const std::vector<double>& x) {
    const std::size_t       n = x.size();
    std::vector<__float128> c(n), s(n);
    for (std::size_t j = 0u; j < n; ++j) {
        const __float128 t = 2 * M_PIq * static_cast<__float128>(j) / static_cast<__float128>(n);
        c[j]               = cosq(t);
        s[j]               = sinq(t);
    }
    std::vector<std::pair<__float128, __float128>> out(n / 2u + 1u);
    for (std::size_t k = 0u; k <= n / 2u; ++k) {
        __float128  re = 0, im = 0;
        std::size_t j  = 0u;
        for (std::size_t i = 0u; i < n; ++i) {
            re += x[i] * c[j];
            im -= x[i] * s[j];
            j += k;
            if (j >= n) {
                j -= n;
            }
        }
        out[k] = {re, im};
    }
    return out;
}

struct errors {
    double rms; // ||X - X*|| / ||X*||
    double max; // max |X - X*| / max |X*|
    double trip; // max |x - inverse(forward(x)) 2 / N| / max |x|
};

template <typename T, typename E>
errors measure(const E& engine, std::size_t n, const std::vector<double>& x,
               const std::vector<std::pair<__float128, __float128>>& ref) {
    std::vector<cx<T>> a(n / 2u + 1u), s(n / 2u);
    for (std::size_t i = 0u; i < n / 2u; ++i) {
        a[i] = {static_cast<T>(x[2u * i]), static_cast<T>(x[2u * i + 1u])};
    }
    engine.forward(a.data(), s.data());
    __float128 num = 0, den = 0, worst = 0, peak = 0;
    for (std::size_t k = 0u; k <= n / 2u; ++k) {
        const __float128 dr = static_cast<__float128>(a[k].re) - ref[k].first;
        const __float128 di = static_cast<__float128>(a[k].im) - ref[k].second;
        const __float128 e2 = dr * dr + di * di;
        const __float128 r2 = ref[k].first * ref[k].first + ref[k].second * ref[k].second;
        num += e2;
        den += r2;
        worst = std::max(worst, sqrtq(e2));
        peak  = std::max(peak, sqrtq(r2));
    }
    // The round trip from the input as T.
    for (std::size_t i = 0u; i < n / 2u; ++i) {
        a[i] = {static_cast<T>(x[2u * i]), static_cast<T>(x[2u * i + 1u])};
    }
    a[n / 2u] = {T(0), T(0)};
    engine.forward(a.data(), s.data());
    const int  e     = engine.inverse(a.data(), s.data());
    const T    back  = std::ldexp(T(1), e) / static_cast<T>(n);
    double     trip  = 0.0;
    for (std::size_t i = 0u; i < n / 2u; ++i) {
        const double r0 = static_cast<double>(static_cast<T>(x[2u * i]));
        const double r1 = static_cast<double>(static_cast<T>(x[2u * i + 1u]));
        trip = std::max(trip, std::fabs(static_cast<double>(a[i].re * back) - r0));
        trip = std::max(trip, std::fabs(static_cast<double>(a[i].im * back) - r1));
    }
    return {static_cast<double>(sqrtq(num / den)), static_cast<double>(worst / peak), trip};
}

template <typename T>
errors errors_at(std::size_t n, const std::vector<double>& x, const std::vector<std::pair<__float128, __float128>>& ref) {
    if (power_of_two(n)) {
        return measure<T>(own<T>(n), n, x, ref);
    }
    return measure<T>(mixed<T>(n), n, x, ref);
}

// ---- the sections -----------------------------------------------------------------------------

/// Every length of the set: N = 2^k f, f in {1, 3, 5, 15}, N a multiple of 8.
std::vector<std::size_t> the_set(std::size_t lo, std::size_t hi, bool with_powers) {
    std::vector<std::size_t> v;
    for (std::size_t f : {1u, 3u, 5u, 15u}) {
        if (f == 1u && !with_powers) {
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

void lengths() {
    const auto all     = the_set(4u, 65536u, true);
    const auto added   = the_set(4u, 65536u, false);
    const auto runtime = the_set(4u, 1048576u, false);
    std::printf("lengths: constant tables to 65536: %zu lengths, of which %zu new (powers of two: %zu); "
                "make() to 2^20: %zu new\n",
                all.size(), added.size(), all.size() - added.size(), runtime.size());
    std::printf("lengths: new, with ms at 48 kHz:");
    for (std::size_t n : added) {
        const double ms = 1000.0 * static_cast<double>(n) / 48000.0;
        if (std::fabs(ms - std::round(ms * 2.0) / 2.0) < 1e-9 && n <= 8192u) {
            std::printf(" %zu (%.4g)", n, ms);
        }
    }
    std::printf("\nlengths: new, every one to 65536:");
    for (std::size_t n : added) {
        std::printf(" %zu", n);
    }
    std::printf("\nlengths: new constants the windows would hold (16 to 8192): %zu\n",
                the_set(16u, 8192u, false).size());
    // The tables' values of T: the core's constants per format.
    std::size_t now = 0u, more = 0u, more_stored = 0u;
    for (std::size_t n : all) {
        if (power_of_two(n)) {
            now += srdif<float>::table_size(n);
        }
        else {
            more += mixed_table_size(n);
            more_stored += mixed_table_size(n, true);
        }
    }
    std::printf("tables: constant values per format, every length to 65536: powers of two (4 to 65536) %zu; new %zu "
                "(x%.2f), or %zu with the radix-f twiddles stored (x%.2f)\n",
                now, more, static_cast<double>(more) / static_cast<double>(now), more_stored,
                static_cast<double>(more_stored) / static_cast<double>(now));
    std::printf("tables: values of T at N:");
    for (std::size_t n : {120u, 128u, 480u, 512u, 960u, 1024u, 1920u, 2048u}) {
        std::printf(" %zu: %zu", n, power_of_two(n) ? srdif<float>::table_size(n) : mixed_table_size(n));
    }
    std::printf("\n");
}

void accuracy() {
    // Sanity: the post table from the trigonometry at f = 1 is the library's, bit for bit.
    std::size_t post_differ = 0u;
    for (std::size_t n = 8u; n <= 65536u; n *= 2u) {
        std::vector<float>  a(n / 2u), b(srdif<float>::table_size(n));
        std::vector<double> c(n / 2u), d(srdif<double>::table_size(n));
        fill_post_any(a.data(), n);
        srdif<float>::fill_tables(b.data(), n);
        fill_post_any(c.data(), n);
        srdif<double>::fill_tables(d.data(), n);
        post_differ += std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) != 0;
        post_differ += std::memcmp(c.data(), d.data(), c.size() * sizeof(double)) != 0;
    }
    std::printf("accuracy: the post table at f = 1 against srdif::fill_tables, 8 to 65536, float and double: %zu differ\n",
                post_differ);
    {
        std::size_t differ = 0u, lengths_checked = 0u;
        for (std::size_t n : the_set(24u, 65536u, false)) {
            const auto          x = signal(n, 5u);
            mixed<float>        a(n), b(n, true);
            mixed<double>       c(n), d(n, true);
            std::vector<cx<float>>  fa(n / 2u + 1u), fb(n / 2u + 1u), sf(n / 2u);
            std::vector<cx<double>> da(n / 2u + 1u), db(n / 2u + 1u), sd(n / 2u);
            for (std::size_t i = 0u; i < n / 2u; ++i) {
                fa[i] = fb[i] = {static_cast<float>(x[2u * i]), static_cast<float>(x[2u * i + 1u])};
                da[i] = db[i] = {x[2u * i], x[2u * i + 1u]};
            }
            a.forward(fa.data(), sf.data());
            b.forward(fb.data(), sf.data());
            c.forward(da.data(), sd.data());
            d.forward(db.data(), sd.data());
            differ += std::memcmp(fa.data(), fb.data(), fa.size() * sizeof(cx<float>)) != 0;
            differ += std::memcmp(da.data(), db.data(), da.size() * sizeof(cx<double>)) != 0;
            ++lengths_checked;
        }
        std::printf("accuracy: twiddles read from the post table against stored, every new length to 65536 (%zu), "
                    "float and double forward: %zu differ\n", lengths_checked, differ);
    }
    std::printf("accuracy: white noise in [-1, 1), seeds 1 to 3; rms = ||X - X*|| / ||X*||, max = max|X - X*| / max|X*|,"
                " trip = max|x - x'| (x in [-1, 1)), worst of the seeds\n");
    std::printf("%6s %3s | %9s %9s %9s | %9s %9s %9s\n", "N", "f", "float rms", "max", "trip", "double rms", "max",
                "trip");
    for (std::size_t n : {96u, 120u, 128u, 160u, 240u, 256u, 384u, 480u, 512u, 640u, 960u, 1024u, 1536u, 1920u, 2048u,
                          2560u, 3840u, 4096u, 7680u, 8192u}) {
        errors ef{0, 0, 0}, ed{0, 0, 0};
        const unsigned seeds = n <= 4096u ? 3u : 1u;
        for (unsigned seed = 1u; seed <= seeds; ++seed) {
            const auto x   = signal(n, seed);
            const auto ref = dft(x);
            const auto a   = errors_at<float>(n, x, ref);
            const auto b   = errors_at<double>(n, x, ref);
            ef             = {std::max(ef.rms, a.rms), std::max(ef.max, a.max), std::max(ef.trip, a.trip)};
            ed             = {std::max(ed.rms, b.rms), std::max(ed.max, b.max), std::max(ed.trip, b.trip)};
        }
        std::printf("%6zu %3" PRIu64 " | %9.3g %9.3g %9.3g | %9.3g %9.3g %9.3g\n", n,
                    static_cast<std::uint64_t>(sketch::split(n).f), ef.rms, ef.max, ef.trip, ed.rms, ed.max, ed.trip);
    }
}

template <typename E, typename T>
double time_ns(const E& engine, std::size_t n) {
    const auto         x = signal(n, 7u);
    std::vector<cx<T>> in(n / 2u + 1u), a(n / 2u + 1u), s(n / 2u);
    for (std::size_t i = 0u; i < n / 2u; ++i) {
        in[i] = {static_cast<T>(x[2u * i]), static_cast<T>(x[2u * i + 1u])};
    }
    const std::size_t   reps = std::max<std::size_t>(1u, (std::size_t{1} << 22u) / n);
    std::vector<double> runs;
    for (int r = 0; r < 21; ++r) {
        const auto t0 = std::chrono::steady_clock::now();
        for (std::size_t i = 0u; i < reps; ++i) {
            std::copy(in.begin(), in.end(), a.begin());
            engine.forward(a.data(), s.data());
        }
        const auto t1 = std::chrono::steady_clock::now();
        runs.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count() / static_cast<double>(reps));
    }
    std::sort(runs.begin(), runs.end());
    return runs.front(); // the fastest batch: the least disturbed on a shared host
}

#if defined(SKETCH_POCKETFFT)
template <typename T>
struct pocket {
    pocketfft::detail::pocketfft_r<T> plan;
    std::size_t                       n;
    explicit pocket(std::size_t len) : plan(len), n(len) {}
    void forward(cx<T>* a, cx<T>*) const { plan.exec(reinterpret_cast<T*>(a), T(1), true); }
};
#endif

template <typename T>
void speed_rows(const char* name) {
    std::printf("speed %s: ns per forward, the fastest of 21 batches, and ns / (N log2 N)\n", name);
    for (std::size_t n : {120u, 128u, 240u, 256u, 480u, 512u, 960u, 1024u, 1920u, 2048u, 3840u, 4096u, 7680u, 8192u}) {
        const double t  = power_of_two(n) ? time_ns<own<T>, T>(own<T>(n), n) : time_ns<mixed<T>, T>(mixed<T>(n), n);
        const double nl = static_cast<double>(n) * std::log2(static_cast<double>(n));
        if (!power_of_two(n)) {
            const double ts = time_ns<mixed<T>, T>(mixed<T>(n, true), n);
            std::printf("  %6zu %-9s %10.1f ns %6.3f\n", n, "stored", ts, ts / nl);
        }
#if defined(SKETCH_POCKETFFT)
        const double p = time_ns<pocket<T>, T>(pocket<T>(n), n);
        std::printf("  %6zu %-9s %10.1f ns %6.3f   pocketfft %10.1f ns %6.3f   ratio %.2f\n", n,
                    power_of_two(n) ? "own" : "sketch", t, t / nl, p, p / nl, t / p);
#else
        std::printf("  %6zu %-9s %10.1f ns %6.3f\n", n, power_of_two(n) ? "own" : "sketch", t, t / nl);
#endif
    }
}

void speed() {
    speed_rows<float>("float");
    speed_rows<double>("double");
}

} // namespace

int main(int argc, char** argv) {
    const char* section = argc > 1 ? argv[1] : "";
    const bool  all     = section[0] == '\0';
    if (all || std::strcmp(section, "lengths") == 0) {
        lengths();
    }
    if (all || std::strcmp(section, "accuracy") == 0) {
        accuracy();
    }
    if (all || std::strcmp(section, "speed") == 0) {
        speed();
    }
    return 0;
}
