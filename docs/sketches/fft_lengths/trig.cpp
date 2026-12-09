// The design's trigonometry, checked (docs/design/fft_lengths.md, section 3): trig_any.h at f = 1
// against the library's own src/fft_trig.h, bit for bit, and its accuracy at f = 1, 3, 5 and 15
// against __float128, over every angle of the first octant of every length to 2^20.
//
//     docs/sketches/fft_lengths/measure.sh trig
//
// Copyright 2026 Timothy Place
//
// Throwaway evidence, as docs/sketches/config-state/ is.

#include <quadmath.h>

#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <initializer_list>

#include "trig_any.h"

namespace {

namespace ft = catenae::detail::fft_trig;

bool same(const ft::wide_real& a, const ft::wide_real& b) {
    return a.m == b.m && (a.m == 0u || a.e == b.e);
}

/// The library's first_octant and the sketch's at f = 1, every k of every 2^l, l = 3 to 20.
void check_same() {
    std::uint64_t angles = 0u;
    std::uint64_t differ = 0u;
    for (int l = 3; l <= 20; ++l) {
        const std::uint64_t oct = (std::uint64_t{1} << static_cast<unsigned>(l)) / 8u;
        for (std::uint64_t k = 0u; k <= oct; ++k) {
            const ft::octant_values a = ft::first_octant(k, l);
            const ft::octant_values b = sketch::first_octant(k, l, 1u);
            ++angles;
            if (!same(a.cos, b.cos) || !same(a.sin, b.sin) || !same(a.one_minus_cos, b.one_minus_cos)
                || !same(a.one_minus_sin, b.one_minus_sin)) {
                ++differ;
            }
        }
    }
    std::printf("same: f = 1 against src/fft_trig.h, every first-octant angle of 2^3 to 2^20: %" PRIu64
                " angles, %" PRIu64 " differ\n",
                angles, differ);
}

/// The error of m 2^e against v, in units of the mantissa's last place (2^e).
double units(const ft::wide_real& x, __float128 v) {
    if (x.m == 0u) {
        return static_cast<double>(fabsq(v));
    }
    const __float128 scaled = ldexpq(v, -x.e);
    return static_cast<double>(fabsq(static_cast<__float128>(x.m) - scaled));
}

/// The error of a double against v, in units of the double's last place.
double ulps(double d, __float128 v) {
    if (v == 0) {
        return d == 0.0 ? 0.0 : 1e300;
    }
    int e = 0;
    frexpq(v, &e);
    const __float128 ulp = ldexpq(static_cast<__float128>(1), e - 53);
    return static_cast<double>(fabsq(static_cast<__float128>(d) - v) / ulp);
}

struct tally {
    std::uint64_t angles      = 0u;
    double        worst_units = 0.0;  // the 64-bit mantissas, worst of the four values
    std::uint64_t float_wrong = 0u;   // a value not the correctly rounded float
    double        worst_float = 0.0;  // in float ulps
    double        worst_ulp   = 0.0;  // the doubles, in ulps of the exact value
    std::uint64_t at_k = 0u, at_n = 0u;
};

double float_ulps(float x, __float128 v) {
    int e = 0;
    frexpq(v, &e);
    const __float128 ulp = ldexpq(static_cast<__float128>(1), e - 24);
    return static_cast<double>(fabsq(static_cast<__float128>(x) - v) / ulp);
}

void one(tally& t, const ft::wide_real& x, __float128 v, std::uint64_t k, std::uint64_t n) {
    const double u = units(x, v);
    if (u > t.worst_units) {
        t.worst_units = u;
        t.at_k        = k;
        t.at_n        = n;
    }
    if (v != 0) {
        // The tables hold each value halved, which moves no rounding: the same check.
        const float  f  = ft::to_sample<float>(ft::halved(x));
        const float  fr = static_cast<float>(v / 2);
        if (std::memcmp(&f, &fr, sizeof f) != 0) {
            ++t.float_wrong;
        }
        const double fu = float_ulps(f, v / 2);
        if (fu > t.worst_float) {
            t.worst_float = fu;
        }
        const double d  = ft::to_sample<double>(ft::halved(x));
        const double du = ulps(d, v / 2);
        if (du > t.worst_ulp) {
            t.worst_ulp = du;
        }
    }
}

/// Every first-octant angle of every n = f 2^l from 8 to 2^20 (n a multiple of 8).
void accuracy(std::uint64_t f, int max_log2) {
    tally         t;
    std::uint64_t lengths = 0u;
    for (int l = 3;; ++l) {
        const std::uint64_t n = f << static_cast<unsigned>(l);
        if (n > (std::uint64_t{1} << static_cast<unsigned>(max_log2))) {
            break;
        }
        ++lengths;
        for (std::uint64_t k = 1u; k <= n / 8u; ++k) {
            const ft::octant_values r = sketch::first_octant(k, l, f);
            // theta = 2 pi k / n; 1 - cos = 2 sin^2(theta/2), 1 - sin = 2 sin^2(pi/4 - theta/2).
            const __float128 theta = 2 * M_PIq * static_cast<__float128>(k) / static_cast<__float128>(n);
            const __float128 sh    = sinq(theta / 2);
            const __float128 sq    = sinq(M_PIq / 4 - theta / 2);
            one(t, r.cos, cosq(theta), k, n);
            one(t, r.sin, sinq(theta), k, n);
            one(t, r.one_minus_cos, 2 * sh * sh, k, n);
            one(t, r.one_minus_sin, 2 * sq * sq, k, n);
            ++t.angles;
        }
    }
    std::printf("accuracy f = %2" PRIu64 ": %2" PRIu64 " lengths %6" PRIu64 " to %7" PRIu64 ", %8" PRIu64
                " angles: 64-bit mantissas within %6.2f units (worst at k = %" PRIu64 " of %" PRIu64
                "); floats not correctly rounded %" PRIu64 " (worst %.4f ulp); doubles within %.4f ulp\n",
                f, lengths, f * 8u, f << static_cast<unsigned>(2 + lengths), t.angles, t.worst_units, t.at_k, t.at_n,
                t.float_wrong, t.worst_float, t.worst_ulp);
}

} // namespace

int main(int argc, char** argv) {
    const bool all = argc < 2;
    if (all || std::strcmp(argv[1], "trig") == 0) {
        check_same();
        for (std::uint64_t f : {1u, 3u, 5u, 15u}) {
            accuracy(f, 20);
        }
    }
    return 0;
}
