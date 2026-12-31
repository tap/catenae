// Copyright 2026 Timothy Place
//
// The sketch's test rows and its dense measures: the cookbook's sections written out, a bell matched
// at DC, its centre and Nyquist (Vicanek, "Matched Second Order Digital Filters", 2016), a biquad's
// row as a state-variable row, and a cascade's gain and delay from its rows in long double.
#ifndef ROWS_SUPPORT_H
#define ROWS_SUPPORT_H
#include <xmmintrin.h>

#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "catenae/biquad.h"
#include "catenae/ramped_biquad.h"
#include "catenae/response.h"
#include "catenae/svf.h"

using namespace catenae;
using row5 = std::array<double, 5>;
constexpr double k_pi = 3.14159265358979323846;

inline row5 lowpass(double f, double q) {
    const double w = 2 * k_pi * f, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al, sh = std::sin(w / 2);
    return {sh * sh / a0, 2 * sh * sh / a0, sh * sh / a0, -2 * c / a0, (1 - al) / a0};
}
inline row5 highpass(double f, double q) {
    const double w = 2 * k_pi * f, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al, ch = std::cos(w / 2);
    return {ch * ch / a0, -2 * ch * ch / a0, ch * ch / a0, -2 * c / a0, (1 - al) / a0};
}
inline row5 bell(double f, double q, double db) {
    const double w = 2 * k_pi * f, al = std::sin(w) / (2 * q), c = std::cos(w), A = std::pow(10, db / 40);
    const double a0 = 1 + al / A;
    return {(1 + al * A) / a0, -2 * c / a0, (1 - al * A) / a0, -2 * c / a0, (1 - al / A) / a0};
}
inline row5 notch(double f, double q) {
    const double w = 2 * k_pi * f, al = std::sin(w) / (2 * q), c = std::cos(w), a0 = 1 + al;
    return {1 / a0, -2 * c / a0, 1 / a0, -2 * c / a0, (1 - al) / a0};
}
inline row5 low_shelf(double f, double q, double db) {
    const double w = 2 * k_pi * f, al = std::sin(w) / (2 * q), cs = std::cos(w), a = std::pow(10, db / 40);
    const double sa = 2 * std::sqrt(a) * al, a0 = (a + 1) + (a - 1) * cs + sa;
    return {a * ((a + 1) - (a - 1) * cs + sa) / a0, 2 * a * ((a - 1) - (a + 1) * cs) / a0,
            a * ((a + 1) - (a - 1) * cs - sa) / a0, -2 * ((a - 1) + (a + 1) * cs) / a0, ((a + 1) + (a - 1) * cs - sa) / a0};
}
inline row5 high_shelf(double f, double q, double db) {
    const double w = 2 * k_pi * f, al = std::sin(w) / (2 * q), cs = std::cos(w), a = std::pow(10, db / 40);
    const double sa = 2 * std::sqrt(a) * al, a0 = (a + 1) - (a - 1) * cs + sa;
    return {a * ((a + 1) + (a - 1) * cs + sa) / a0, -2 * a * ((a - 1) + (a + 1) * cs) / a0,
            a * ((a + 1) + (a - 1) * cs - sa) / a0, 2 * ((a - 1) - (a + 1) * cs) / a0, ((a + 1) - (a - 1) * cs - sa) / a0};
}

inline row5 matched_bell(double f, double q, double db) {
    const double w = 2 * k_pi * f, G = std::pow(10.0, db / 20), z = 1 / (2 * q);
    // Damping split so that a cut is the boost's inverse in shape: the pole's Q is q times sqrt(G).
    const double zp = z / std::sqrt(G);
    const double a2 = std::exp(-2 * zp * w);
    const double a1 = zp <= 1 ? -2 * std::exp(-zp * w) * std::cos(std::sqrt(1 - zp * zp) * w)
                              : -2 * std::exp(-zp * w) * std::cosh(std::sqrt(zp * zp - 1) * w);
    const double A0 = (1 + a1 + a2) * (1 + a1 + a2), A1 = (1 - a1 + a2) * (1 - a1 + a2), A2 = -4 * a2;
    const double p1 = std::sin(w / 2) * std::sin(w / 2), p0 = 1 - p1, p2 = 4 * p0 * p1;
    const double R1 = (A0 * p0 + A1 * p1 + A2 * p2) * G * G, R2 = (-A0 + A1 + 4 * (p0 - p1) * A2) * G * G;
    const double B0 = A0, B2 = (R1 - R2 * p1 - B0) / (4 * p1 * p1), B1 = R2 + B0 + 4 * (p1 - p0) * B2;
    const double W  = 0.5 * (std::sqrt(B0) + std::sqrt(std::fmax(B1, 0.0)));
    const double b0 = 0.5 * (W + std::sqrt(std::fmax(W * W + B2, 0.0)));
    const double b1 = 0.5 * (std::sqrt(B0) - std::sqrt(std::fmax(B1, 0.0)));
    return {b0, b1, -B2 / (4 * b0), a1, a2};
}

/// A biquad's row as a state-variable row, g, k, m0, m1, m2.
inline row5 as_svf(const row5& c) {
    const double pa = 1 + c[3] + c[4], ma = 1 - c[3] + c[4], g = std::sqrt(pa / ma), a0 = 4 / ma;
    const double k = a0 * (1 - c[4]) / (2 * g), n2 = (c[0] - c[1] + c[2]) / ma, n0 = (c[0] + c[1] + c[2]) / pa;
    const double n1 = a0 * (c[0] - c[2]) / (2 * g);
    return {g, k, n2, n1 - n2 * k, n0 - n2};
}

template <typename T, std::size_t K>
std::array<std::array<T, 5>, K> cast_rows(const std::array<row5, K>& r) {
    std::array<std::array<T, 5>, K> out{};
    for (std::size_t s = 0; s < K; ++s)
        for (std::size_t j = 0; j < 5; ++j) out[s][j] = static_cast<T>(r[s][j]);
    return out;
}

/// The rows a biquad design holds, as numbers (a fixed design's words over 2^30).
template <typename S, std::size_t K>
std::array<row5, K> held_rows(const biquad_design<S, K>& d) {
    std::array<row5, K> out{};
    const double        unit = format_traits<S>::is_fixed_point ? 1073741824.0 : 1.0;
    for (std::size_t s = 0; s < K; ++s)
        for (std::size_t j = 0; j < 5; ++j) out[s][j] = static_cast<double>(d.table()[s][j]) / unit;
    return out;
}

/// The delay of the rows at f, each quadratic's by the derivative of its phase, in long double.
template <std::size_t K>
double delay_at(const std::array<row5, K>& r, double f) {
    using C      = std::complex<long double>;
    const C    z = std::polar(1.0L, -2 * 3.14159265358979323846264338327950288L * static_cast<long double>(f)), z2 = z * z;
    long double t = 0;
    for (const row5& c : r)
        t += std::real((C(c[1]) * z + C(2 * c[2]) * z2) / (C(c[0]) + C(c[1]) * z + C(c[2]) * z2))
             - std::real((C(c[3]) * z + C(2 * c[4]) * z2) / (C(1) + C(c[3]) * z + C(c[4]) * z2));
    return static_cast<double>(t);
}
template <std::size_t K>
double gain_at(const std::array<row5, K>& r, double f) {
    using C   = std::complex<long double>;
    const C z = std::polar(1.0L, -2 * 3.14159265358979323846264338327950288L * static_cast<long double>(f)), z2 = z * z;
    C       h = 1;
    for (const row5& c : r) h *= (C(c[0]) + C(c[1]) * z + C(c[2]) * z2) / (C(1) + C(c[3]) * z + C(c[4]) * z2);
    return static_cast<double>(std::abs(h));
}

/// The largest departure of the rows' delay from `nominal` over `points` frequencies spaced evenly
/// from 0 to 1/2, their ends left out by a half step so that no point is a zero; `floor`, above 0,
/// leaves out the points whose gain is under that fraction of the largest.
template <std::size_t K>
double dense_deviation(const std::array<row5, K>& r, double nominal, double floor = 0.0, int points = 20000) {
    double peak = 0, most = 0;
    if (floor > 0)
        for (int i = 0; i < points; ++i) peak = std::fmax(peak, gain_at(r, (i + 0.5) / (2.0 * points)));
    for (int i = 0; i < points; ++i) {
        const double f = (i + 0.5) / (2.0 * points);
        if (floor > 0 && gain_at(r, f) < floor * peak) continue;
        most = std::fmax(most, std::fabs(delay_at(r, f) - nominal));
    }
    return most;
}

template <typename A, typename B>
bool same_bits(const A& a, const B& b) {
    return sizeof a == sizeof b && std::memcmp(&a, &b, sizeof a) == 0;
}
template <typename E>
const char* said(const E& e) {
    return e ? "made" : status_words(e.error());
}
#endif
