/// @file exhaust.cpp
/// The skeleton's fits over every word, or every float, of their ranges, against the functions in
/// long double: what docs/design/control.md quotes as `exhaust`. Throwaway. Four threads.
//
// Copyright 2026 Timothy Place
//
//   cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
//   build-control/exhaust                 # every section, about five minutes
//   build-control/exhaust fit_fixed       # one of: fit_float fit_double fit_fixed fit_words octaves_fixed
//                                         #         octaves_float octaves_double

#include <algorithm>
#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <random>
#include <string>
#include <thread>
#include <vector>

#include "control_sketch.h"

namespace {

constexpr long double k_half_pi = 1.57079632679489661923132169163975144L;
constexpr unsigned    k_threads = 4;

/// tan(pi c / 2) of c on (0, 1), by its reciprocal above a half, where 1 - c is exact.
long double tangent(long double c) {
    return c <= 0.5L ? std::tan(k_half_pi * c) : 1.0L / std::tan(k_half_pi * (1.0L - c));
}

float float_of(std::uint32_t bits) {
    float v;
    std::memcpy(&v, &bits, sizeof v);
    return v;
}

std::uint32_t bits_of(float v) {
    std::uint32_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    return bits;
}

/// Runs `body(index, part)` for every index of [first, last], in k_threads threads, each with a
/// `Part` of its own, and returns the parts for the caller to join.
template <typename Part, typename Body>
std::vector<Part> over(std::uint64_t first, std::uint64_t last, Body body) {
    std::vector<Part>        parts(k_threads);
    std::vector<std::thread> threads;
    const std::uint64_t      count = last - first + 1;
    for (unsigned t = 0; t < k_threads; ++t) {
        threads.emplace_back([&, t] {
            const std::uint64_t from = first + count * t / k_threads;
            const std::uint64_t to   = first + count * (t + 1) / k_threads;
            for (std::uint64_t i = from; i < to; ++i) {
                body(i, parts[t]);
            }
        });
    }
    for (std::thread& t : threads) {
        t.join();
    }
    return parts;
}

struct worst {
    long double   most = 0.0L, sum = 0.0L;
    std::uint64_t count = 0, same = 0, falls = 0, apart = 0;
};

worst joined(const std::vector<worst>& parts) {
    worst all;
    for (const worst& p : parts) {
        all.most = std::max(all.most, p.most);
        all.sum += p.sum;
        all.count += p.count;
        all.same += p.same;
        all.falls += p.falls;
        all.apart = std::max(all.apart, p.apart);
    }
    return all;
}

void fit_float() {
    std::printf("== exhaust fit_float: g by the fit in float, over every float c from 0.0002 to 0.9998\n");
    const std::uint32_t first = bits_of(0.0002f), last = bits_of(0.9998f);
    std::vector<worst>  fit = over<worst>(first, last, [](std::uint64_t i, worst& w) {
        const float       c     = float_of(static_cast<std::uint32_t>(i));
        const long double exact = tangent(static_cast<long double>(c));
        const float       g     = sketch::fit_g(c);
        const float       t     = sketch::tan_g(c);
        w.most                  = std::max(w.most, std::fabs(static_cast<long double>(g) / exact - 1.0L));
        w.sum                   = std::max(w.sum, std::fabs(static_cast<long double>(t) / exact - 1.0L)); // tan's worst
        w.same += g == t ? 1u : 0u;
        w.falls += g < sketch::fit_g(float_of(static_cast<std::uint32_t>(i) - 1u)) ? 1u : 0u;
        ++w.count;
    });
    long double tan_worst = 0.0L;
    for (const worst& p : fit) {
        tan_worst = std::max(tan_worst, p.sum);
    }
    const worst all = joined(fit);
    std::printf("  %" PRIu64 " floats: the fit within %.3Lf of 2^-24 of the tangent of the float (%.2Le cents); tan in float, the\n"
                "  host's, within %.3Lf; the two give the same word at %.1f%%; the fit falls from one float to the next at %" PRIu64 "\n",
                all.count, all.most * 16777216.0L, 1200.0L * std::log2(1.0L + all.most), tan_worst * 16777216.0L,
                100.0 * static_cast<double>(all.same) / static_cast<double>(all.count), all.falls);
}

/// The float fit at another degree: R by Horner in float, each coefficient the double's nearest float.
template <std::size_t N>
float fit_g_at(float c, const std::array<double, N>& r) noexcept {
    const float u   = c * c;
    float       acc = static_cast<float>(r[N - 1]);
    for (std::size_t i = N - 1; i-- > 0;) {
        acc = static_cast<float>(r[i]) + acc * u;
    }
    return (c * acc) / ((1.0f - c) * (1.0f + c));
}

void fit_degrees() {
    std::printf("== exhaust fit_degrees: g by the fit in float at each degree, over every float c from 0.0002 to 0.9998\n");
    struct part {
        long double three = 0.0L, four = 0.0L, five = 0.0L, six = 0.0L, seven = 0.0L;
    };
    const std::vector<part> parts = over<part>(bits_of(0.0002f), bits_of(0.9998f), [](std::uint64_t i, part& p) {
        const float       c     = float_of(static_cast<std::uint32_t>(i));
        const long double exact = tangent(static_cast<long double>(c));
        const auto        off   = [exact](float g) { return std::fabs(static_cast<long double>(g) / exact - 1.0L); };
        p.three = std::max(p.three, off(fit_g_at(c, sketch::k_tan_quotient_3)));
        p.four  = std::max(p.four, off(fit_g_at(c, sketch::k_tan_quotient_4)));
        p.five  = std::max(p.five, off(sketch::fit_g(c)));
        p.six   = std::max(p.six, off(fit_g_at(c, sketch::k_tan_quotient_6)));
        p.seven = std::max(p.seven, off(fit_g_at(c, sketch::k_tan_quotient_7)));
    });
    part all;
    for (const part& p : parts) {
        all.three = std::max(all.three, p.three);
        all.four  = std::max(all.four, p.four);
        all.five  = std::max(all.five, p.five);
        all.six   = std::max(all.six, p.six);
        all.seven = std::max(all.seven, p.seven);
    }
    const long double unit = 16777216.0L;
    std::printf("  within, of 2^-24 of the tangent of the float: degree 3 %.2Lf; degree 4 %.3Lf; degree 5 %.3Lf; degree 6 %.3Lf; "
                "degree 7 %.3Lf\n",
                all.three * unit, all.four * unit, all.five * unit, all.six * unit, all.seven * unit);
}

/// A range of one point in fixed point (design 6.2): a float corner's two clamp words, the lowest
/// rounded up and the highest down as the design was audited, against the one nearest word.
void one_point() {
    std::printf("== exhaust one_point: every float corner from 1e-4 to 0.49 of the rate as a range of one point, in q31\n");
    struct part {
        std::uint64_t count = 0, crossed = 0, two_g = 0;
        float         highest_crossed = 0.0f;
    };
    const std::vector<part> parts = over<part>(bits_of(1e-4f), bits_of(0.49f), [](std::uint64_t i, part& p) {
        const float       corner = float_of(static_cast<std::uint32_t>(i));
        const long double word   = 2.0L * static_cast<long double>(corner) * 2147483648.0L;
        const auto        up     = static_cast<std::int32_t>(std::ceil(word));
        const auto        down   = static_cast<std::int32_t>(std::floor(word));
        ++p.count;
        if (up > down) {
            ++p.crossed;
            p.highest_crossed = std::max(p.highest_crossed, corner);
            p.two_g += sketch::fit_g_q26(up) != sketch::fit_g_q26(down) ? 1u : 0u;
        }
    });
    part all;
    for (const part& p : parts) {
        all.count   += p.count;
        all.crossed += p.crossed;
        all.two_g   += p.two_g;
        all.highest_crossed = std::max(all.highest_crossed, p.highest_crossed);
    }
    std::printf("  %" PRIu64 " corners: at %" PRIu64 " the corner is on no q31 word, so the lowest rounded up is one word above the\n"
                "  highest rounded down (the highest such corner %.9g, 2^-9 being %.9g); at %" PRIu64 " of them the two words give two g\n",
                all.count, all.crossed, static_cast<double>(all.highest_crossed), 1.0 / 512.0, all.two_g);
}

void fit_double() {
    std::printf("== exhaust fit_double: g by the fit in double, two samples of 40 million doubles c from 2e-5 to 0.99998, half\n"
                "   of each spread by the logarithm of c and half by that of 1 - c\n");
    struct part {
        long double ten = 0.0L, eleven = 0.0L, tan = 0.0L, square_ten = 0.0L, square_eleven = 0.0L;
    };
    // Two samples of 40 million, by two seeds: the largest of a sample is not the type's, and the second shows by how much
    // it moves. The root of the mean square is steadier, and is of both together.
    part all;
    for (const std::uint64_t seed : {1u, 2u}) {
        const std::vector<part> parts = over<part>(0, 39999999, [seed](std::uint64_t i, part& p) {
            std::mt19937_64 gen(i * 0x9e3779b97f4a7c15ull + seed);
            const double    unit  = static_cast<double>(gen() >> 11u) * 0x1.0p-53;
            const double    low   = 2e-5 * std::exp(unit * std::log(0.5 / 2e-5));
            const double    c     = (i % 2u) == 0u ? low : 1.0 - low;
            const long double exact  = tangent(static_cast<long double>(c));
            const long double ten    = static_cast<long double>(sketch::fit_g(c, sketch::k_tan_quotient_f64)) / exact - 1.0L;
            const long double eleven = static_cast<long double>(sketch::fit_g(c, sketch::k_tan_quotient_f64_11)) / exact - 1.0L;
            p.ten           = std::max(p.ten, std::fabs(ten));
            p.eleven        = std::max(p.eleven, std::fabs(eleven));
            p.square_ten    += ten * ten;
            p.square_eleven += eleven * eleven;
            p.tan = std::max(p.tan, std::fabs(static_cast<long double>(sketch::tan_g(c)) / exact - 1.0L));
        });
        part sample;
        for (const part& p : parts) {
            sample.ten    = std::max(sample.ten, p.ten);
            sample.eleven = std::max(sample.eleven, p.eleven);
            all.tan       = std::max(all.tan, p.tan);
            all.square_ten    += p.square_ten;
            all.square_eleven += p.square_eleven;
        }
        std::printf("  the sample of seed %llu: the largest found at degree 10 is %.3Lf of 2^-53, at degree 11 %.3Lf\n",
                    static_cast<unsigned long long>(seed), sample.ten * 9007199254740992.0L, sample.eleven * 9007199254740992.0L);
        all.ten    = std::max(all.ten, sample.ten);
        all.eleven = std::max(all.eleven, sample.eleven);
    }
    std::printf("  the root of the mean square over both, in 2^-53: degree 10 %.4Lf, degree 11 %.4Lf\n",
                std::sqrt(all.square_ten / 80000000.0L) * 9007199254740992.0L, std::sqrt(all.square_eleven / 80000000.0L) * 9007199254740992.0L);
    const long double unit = 9007199254740992.0L;
    std::printf("  the largest found over both: degree 10 %.3Lf of 2^-53 of the tangent of the double; degree 11 %.3Lf; tan in double, the host's, %.3Lf\n",
                all.ten * unit, all.eleven * unit, all.tan * unit);
}

void fit_fixed() {
    std::printf("== exhaust fit_fixed: g in Q5.26 by the fit in integers, over every q31 word c from 429,497 (0.0002) to\n"
                "   2,104,534,016 (twice the float nearest 0.49)\n");
    struct part {
        long double   low_round = 0.0L, low_floor = 0.0L, high_round = 0.0L, high_floor = 0.0L, sum_round = 0.0L, sum_floor = 0.0L;
        long double   rel_round = 0.0L;
        std::uint64_t low = 0, falls = 0, count = 0;
        std::int32_t  most = 0;
    };
    const std::vector<part> parts = over<part>(429497, 2104534016, [](std::uint64_t i, part& p) {
        const auto        c     = static_cast<std::int32_t>(i);
        const long double exact = tangent(static_cast<long double>(c) / 2147483648.0L) * 67108864.0L;
        const std::int32_t r = sketch::fit_g_q26(c), f = sketch::fit_g_q26_floored(c);
        const long double  er = static_cast<long double>(r) - exact, ef = static_cast<long double>(f) - exact;
        if (c <= 1073741824) {
            p.low_round = std::max(p.low_round, std::fabs(er));
            p.low_floor = std::max(p.low_floor, std::fabs(ef));
            p.sum_round += er;
            p.sum_floor += ef;
            ++p.low;
        }
        else {
            p.high_round = std::max(p.high_round, std::fabs(er));
            p.high_floor = std::max(p.high_floor, std::fabs(ef));
            p.rel_round  = std::max(p.rel_round, std::fabs(er) / exact);
        }
        p.falls += r < sketch::fit_g_q26(c - 1) ? 1u : 0u;
        p.most = std::max(p.most, r);
        ++p.count;
    });
    part all;
    for (const part& p : parts) {
        all.low_round  = std::max(all.low_round, p.low_round);
        all.low_floor  = std::max(all.low_floor, p.low_floor);
        all.high_round = std::max(all.high_round, p.high_round);
        all.high_floor = std::max(all.high_floor, p.high_floor);
        all.rel_round  = std::max(all.rel_round, p.rel_round);
        all.sum_round += p.sum_round;
        all.sum_floor += p.sum_floor;
        all.low += p.low;
        all.falls += p.falls;
        all.count += p.count;
        all.most = std::max(all.most, p.most);
    }
    std::printf("  %" PRIu64 " words. To a quarter of the rate, the quotient rounded: within %.3Lf of the last bit of the tangent,\n"
                "  %+.3Lf in the mean; floored, as audited: %.3Lf and %+.3Lf. Above a quarter: %.2Lf rounded (%.2Le of g) and %.2Lf floored.\n"
                "  Rounded, it falls from one word to the next at %" PRIu64 " words, and its largest word is %d (2^31 is 2147483648).\n",
                all.count, all.low_round, all.sum_round / static_cast<long double>(all.low), all.low_floor,
                all.sum_floor / static_cast<long double>(all.low), all.high_round, all.rel_round, all.high_floor, all.falls,
                all.most);
    std::printf("  at the clamp's lowest word, 429,497: %d; the smallest c whose divisor is not 0 is 2^15, and below it the\n"
                "  function is not defined\n",
                sketch::fit_g_q26(429497));
}

/// The fixed-point designer's g of a float corner, in cycles per sample: tan in float, rounded to
/// Q5.26, a tie to the even word.
std::int32_t designer_word(float f) {
    return static_cast<std::int32_t>(std::nearbyint(static_cast<double>(sketch::tan_g(2.0f * f)) * 67108864.0));
}

void fit_words() {
    std::printf("== exhaust fit_words: the fit's word against the designer's (tan in float of the corner, rounded to Q5.26),\n"
                "   over every float corner of a band, in cycles per sample; the control's word is 2 f rounded to q31\n");
    const float edges[] = {1e-4f, 1e-3f, 1e-2f, 0.1f, 0.25f, 0.49f};
    for (int b = 0; b < 5; ++b) {
        const std::vector<worst> parts =
            over<worst>(bits_of(edges[b]), bits_of(edges[b + 1]), [](std::uint64_t i, worst& w) {
                const float        f     = float_of(static_cast<std::uint32_t>(i));
                const auto         c     = static_cast<std::int32_t>(std::llround(2.0 * static_cast<double>(f) * 2147483648.0));
                const std::int32_t his   = designer_word(f);
                const std::int32_t mine  = sketch::fit_g_q26(c), floored = sketch::fit_g_q26_floored(c);
                w.same += mine == his ? 1u : 0u;
                w.falls += floored == his ? 1u : 0u; // the floored fit's share, in this field
                w.apart = std::max<std::uint64_t>(w.apart, static_cast<std::uint64_t>(std::llabs(static_cast<long long>(mine) - his)));
                w.most  = std::max(w.most, std::fabs(static_cast<long double>(mine) / static_cast<long double>(his) - 1.0L));
                ++w.count;
            });
        const worst all = joined(parts);
        std::printf("  %-7g to %-5g: %10" PRIu64 " corners; the same word at %5.1f%% (floored, %5.1f%%), at most %" PRIu64
                    " of the last bit apart, %.2Le of g (%.2Le cents)\n",
                    static_cast<double>(edges[b]), static_cast<double>(edges[b + 1]), all.count,
                    100.0 * static_cast<double>(all.same) / static_cast<double>(all.count),
                    100.0 * static_cast<double>(all.falls) / static_cast<double>(all.count), all.apart, all.most,
                    1200.0L * std::log2(1.0L + all.most));
    }
}

void octaves_fixed() {
    std::printf("== exhaust octaves_fixed: c in q31 of o in Q7.24, over every word of the 34 octaves below Nyquist\n");
    struct part {
        long double   lsb = 0.0L, top8 = 0.0L, top18 = 0.0L;
        std::uint64_t falls = 0, count = 0;
    };
    const std::uint64_t     words = 34ull << 24u;
    const std::vector<part> parts = over<part>(1, words, [](std::uint64_t i, part& p) {
        const auto         o     = -static_cast<std::int32_t>(i);
        const long double  exact = std::exp2(static_cast<long double>(o) / 16777216.0L) * 2147483648.0L;
        const std::int32_t got   = sketch::octaves_q31(o);
        p.lsb                    = std::max(p.lsb, std::fabs(static_cast<long double>(got) - exact));
        if (i <= (18ull << 24u)) {
            const long double off = std::fabs(1200.0L * std::log2(static_cast<long double>(got) / exact));
            p.top18               = std::max(p.top18, off);
            if (i <= (8ull << 24u)) {
                p.top8 = std::max(p.top8, off);
            }
        }
        p.falls += got > sketch::octaves_q31(o + 1) ? 1u : 0u;
        ++p.count;
    });
    part all;
    for (const part& p : parts) {
        all.lsb   = std::max(all.lsb, p.lsb);
        all.top8  = std::max(all.top8, p.top8);
        all.top18 = std::max(all.top18, p.top18);
        all.falls += p.falls;
        all.count += p.count;
    }
    std::printf("  %" PRIu64 " words: within %.2Lf of q31's last bit of 2^o; as a pitch within %.3Le cents over the top 8 octaves and\n"
                "  %.4Lf over the top 18; it falls as o rises at %" PRIu64 " words\n",
                all.count, all.lsb, all.top8, all.top18, all.falls);
    for (const std::int32_t o : {0, -1, -(1 << 24), -(31 << 24), -(32 << 24), -(32 << 24) - 1, -(33 << 24), INT32_MIN}) {
        std::printf("  o = %d (%.7f octaves): the word %d\n", o, static_cast<double>(o) / 16777216.0, sketch::octaves_q31(o));
    }
}

void octaves_float() {
    std::printf("== exhaust octaves_float: c of o in float by the log domain's quotient, over every float o from -18 to -2^-30\n");
    struct part {
        long double   most = 0.0L;
        float         top  = 0.0f;
        std::uint64_t falls = 0, count = 0;
    };
    // Negative floats: a larger pattern is a larger magnitude, so a lower o.
    const std::vector<part> parts = over<part>(bits_of(-0x1.0p-30f), bits_of(-18.0f), [](std::uint64_t i, part& p) {
        const float       o     = float_of(static_cast<std::uint32_t>(i));
        const long double exact = std::exp2(static_cast<long double>(o));
        const float       got   = sketch::octaves_fit(o);
        p.most                  = std::max(p.most, std::fabs(static_cast<long double>(got) / exact - 1.0L));
        p.top                   = std::max(p.top, got);
        p.falls += got > sketch::octaves_fit(float_of(static_cast<std::uint32_t>(i) - 1u)) ? 1u : 0u;
        ++p.count;
    });
    part all;
    for (const part& p : parts) {
        all.most = std::max(all.most, p.most);
        all.top  = std::max(all.top, p.top);
        all.falls += p.falls;
        all.count += p.count;
    }
    std::printf("  %" PRIu64 " floats: within %.3Lf of 2^-24 of 2^o (%.3Le cents); the largest result %.9g; it falls as o rises at\n"
                "  %" PRIu64 " floats\n",
                all.count, all.most * 16777216.0L, 1200.0L * std::log2(1.0L + all.most), static_cast<double>(all.top), all.falls);
    // Every float from -2^-30 up to the largest below 0, and the ends.
    float         top = 0.0f, bottom = 2.0f;
    std::uint64_t ones = 0, near = 0;
    for (std::uint32_t i = bits_of(-0x1.0p-30f); i >= 0x80000001u; --i) {
        const float got = sketch::octaves_fit(float_of(i));
        top             = std::max(top, got);
        bottom          = std::min(bottom, got);
        ones += got == 1.0f ? 1u : 0u;
        ++near;
    }
    std::printf("  over the %" PRIu64 " floats from -2^-30 up to the largest below 0: results from %.9g to %.9g, exactly 1 at %" PRIu64 "\n",
                near, static_cast<double>(bottom), static_cast<double>(top), ones);
    std::uint64_t exact_one = 0;
    for (std::uint32_t i = 0x80000001u; i <= bits_of(-1.0f); ++i) {
        exact_one += sketch::octaves_fit(float_of(i)) == 1.0f ? 1u : 0u;
    }
    std::printf("  floats below 0 whose result is exactly 1: %" PRIu64 "\n", exact_one);
    const float nan = std::nanf("");
    for (const float o : {nan, INFINITY, 1.0f, 0.0f, -0.0f, -1.0e-45f, -1.0f, -126.0f, std::nextafterf(-126.0f, -200.0f), -200.0f, -INFINITY}) {
        std::printf("  o = %-14.9g gives %.9g\n", static_cast<double>(o), static_cast<double>(sketch::octaves_fit(o)));
    }
}

void octaves_double() {
    std::printf("== exhaust octaves_double: c of o in double, 40 million doubles o from -18 to 0\n");
    struct part {
        long double own = 0.0L, log_domain = 0.0L;
        double      top = 0.0;
    };
    const std::vector<part> parts = over<part>(0, 39999999, [](std::uint64_t i, part& p) {
        std::mt19937_64   gen(i * 0x9e3779b97f4a7c15ull + 7u);
        const double      o     = -18.0 * static_cast<double>(gen() >> 11u) * 0x1.0p-53;
        const long double exact = std::exp2(static_cast<long double>(o));
        const double      got   = sketch::octaves_fit(o);
        p.own                   = std::max(p.own, std::fabs(static_cast<long double>(got) / exact - 1.0L));
        p.top                   = std::max(p.top, got);
        // The log domain's quotient, degree 5, by Horner in double: what the audit measured.
        if (o < 0.0) {
            const double n   = std::floor(o);
            const double f   = o - n;
            double       acc = static_cast<double>(sketch::cd::k_exp2_quotient[5]) / 1073741824.0;
            for (std::size_t j = 5; j-- > 0;) {
                acc = static_cast<double>(sketch::cd::k_exp2_quotient[j]) / 1073741824.0 + acc * f;
            }
            p.log_domain = std::max(p.log_domain, std::fabs(static_cast<long double>(std::ldexp(1.0 + f * acc, static_cast<int>(n))) / exact - 1.0L));
        }
    });
    part all;
    for (const part& p : parts) {
        all.own        = std::max(all.own, p.own);
        all.log_domain = std::max(all.log_domain, p.log_domain);
        all.top        = std::max(all.top, p.top);
    }
    std::printf("  a quotient of degree 10: within %.3Lf of 2^-53 of 2^o (%.2Le cents), the largest result %.17g; the log domain's\n"
                "  quotient, degree 5, in double: within %.3Le of 2^o\n",
                all.own * 9007199254740992.0L, 1200.0L * std::log2(1.0L + all.own), all.top, all.log_domain);
    // The uniform sample is thin near o = 0: 40 million more, -o spread by its logarithm from 2^-40 to 18.
    const std::vector<part> near = over<part>(0, 39999999, [](std::uint64_t i, part& p) {
        std::mt19937_64   gen(i * 0x9e3779b97f4a7c15ull + 11u);
        const double      unit  = static_cast<double>(gen() >> 11u) * 0x1.0p-53;
        const double      o     = -std::exp2(-40.0 + unit * (40.0 + std::log2(18.0)));
        const long double exact = std::exp2(static_cast<long double>(o));
        p.own                   = std::max(p.own, std::fabs(static_cast<long double>(sketch::octaves_fit(o)) / exact - 1.0L));
    });
    long double close = 0.0L;
    for (const part& p : near) {
        close = std::max(close, p.own);
    }
    std::printf("  a second sample of 40 million, -o spread by its logarithm from 2^-40 to 18: the largest found is %.3Lf of 2^-53\n",
                close * 9007199254740992.0L);
    const double nan = std::nan("");
    for (const double o : {nan, static_cast<double>(INFINITY), 0.0, -4.9e-324, -1.0, -1022.0, std::nextafter(-1022.0, -2000.0),
                           static_cast<double>(-INFINITY)}) {
        std::printf("  o = %-24.17g gives %.17g\n", o, sketch::octaves_fit(o));
    }
}

} // namespace

int main(int argc, char** argv) {
    const struct {
        const char* name;
        void (*run)();
    } sections[] = {{"fit_float", fit_float},         {"fit_degrees", fit_degrees},     {"fit_double", fit_double},
                    {"fit_fixed", fit_fixed},         {"fit_words", fit_words},         {"one_point", one_point},
                    {"octaves_fixed", octaves_fixed}, {"octaves_float", octaves_float}, {"octaves_double", octaves_double}};
    for (const auto& s : sections) {
        bool wanted = argc < 2;
        for (int i = 1; i < argc; ++i) {
            wanted = wanted || std::string(argv[i]) == s.name;
        }
        if (wanted) {
            s.run();
        }
    }
    return 0;
}
