// Copyright 2026 Timothy Place and the catenae contributors
//
// Every value of the generated include/catenae/iir_tables.h against DspTap's own designs at
// 4b30a02, bit for bit: the nonlinear half-bands and the Chebyshev II as DspTap's constant
// evaluator gives them, the near-linear half-bands and the guard band FIRs as its committed rows.
// DspTap is C++20, so, like srt_rational_fingerprints.cpp, this program is built and run out of
// tree, never by a catenae build, with a configured catenae build's generated headers on the path:
//
//   git -C DspTap worktree add ../dsptap-4b30a02 4b30a02
//   g++-13 -std=c++20 -O1 -ffp-contract=off -fconstexpr-ops-limit=1000000000
//          -fconstexpr-loop-limit=10000000 -I build/generated/include -I include
//          -I dsptap-4b30a02/include tools/reference/dsptap_iir_tables_check.cpp -o check
//   ./check     # prints "1020 values checked, 0 differ" and exits 0
#include <bit>
#include <cstdint>
#include <cstdio>
#include <span>

#include <tap/dsp/iir_design.h>
#include <tap/dsp/iir_tables.h>

#include "catenae/iir_tables.h"

static int  bad = 0, checked = 0;
static void same(double a, double b, const char* what, int k0, int k1, int k2, int k3, std::size_t i) {
    ++checked;
    if (std::bit_cast<std::uint64_t>(a) != std::bit_cast<std::uint64_t>(b)) {
        ++bad;
        std::printf("DIFF %s <%d,%d,%d,%d>[%zu]: %a vs %a\n", what, k0, k1, k2, k3, i, a, b);
    }
}
static void same_i(long a, long b, const char* what, int k0, int k1, int k2, int k3) {
    ++checked;
    if (a != b) {
        ++bad;
        std::printf("DIFF %s <%d,%d,%d,%d>: %ld vs %ld\n", what, k0, k1, k2, k3, a, b);
    }
}

template <int A, int N, int D, int V>
void nl() {
    using C           = catenae::nonlinear_halfband_design<A, N, D, V>;
    constexpr auto& t = tap::dsp::k_nonlinear_halfband<A, N, D, V>;
    same_i(C::order, t.order, "nl.order", A, N, D, V);
    same_i(long(C::count), long(t.count), "nl.count", A, N, D, V);
    same(C::f_pass, t.f_pass, "nl.f_pass", A, N, D, V, 0);
    same(C::stopband_db, t.stopband_db, "nl.stopband_db", A, N, D, V, 0);
    for (std::size_t i = 0; i < t.count; ++i)
        same(C::coefficients[i], t.coefficients[i], "nl.a", A, N, D, V, i);
}
template <int A, int N, int D, int V>
void nlin() {
    using C           = catenae::near_linear_halfband_design<A, N, D, V>;
    constexpr auto& t = tap::dsp::k_near_linear_halfband<A, N, D, V>;
    same_i(C::order, t.order, "lin.order", A, N, D, V);
    same_i(C::delay, t.delay, "lin.delay", A, N, D, V);
    same(C::stopband_db, t.stopband_db, "lin.stopband_db", A, N, D, V, 0);
    same(C::delay_deviation, t.delay_deviation, "lin.dev", A, N, D, V, 0);
    same(C::pole_radius, t.pole_radius, "lin.radius", A, N, D, V, 0);
    same_i(long(C::sections.size()), long(t.sections.size()), "lin.size", A, N, D, V);
    for (std::size_t i = 0; i < t.sections.size(); ++i)
        same(C::sections[i], t.sections[i], "lin.c", A, N, D, V, i);
}
template <int A, int N, int D, int V>
void all_d() {
    nl<A, N, D, V>();
    nlin<A, N, D, V>();
}
template <int A, int N, int D>
void prof() {
    all_d<A, N, D, 1>();
    all_d<A, N, D, 2>();
    all_d<A, N, D, 4>();
    all_d<A, N, D, 8>();
}

template <int A, int N, int D, int O>
void cb() {
    using C           = catenae::guard_band_cheby2_design<A, N, D, O>;
    constexpr auto& t = tap::dsp::k_guard_band_cheby2<A, N, D, O>;
    same_i(C::order, t.order, "cb.order", A, N, D, O);
    same_i(long(C::count), long(t.count), "cb.count", A, N, D, O);
    same(C::stop_edge, t.stop_edge, "cb.edge", A, N, D, O, 0);
    for (std::size_t i = 0; i < t.count; ++i) {
        const auto& s = t.sections[i];
        same(C::sections[5 * i], s.b0, "cb.b0", A, N, D, O, i);
        same(C::sections[5 * i + 1], s.b1, "cb.b1", A, N, D, O, i);
        same(C::sections[5 * i + 2], s.b2, "cb.b2", A, N, D, O, i);
        same(C::sections[5 * i + 3], s.a1, "cb.a1", A, N, D, O, i);
        same(C::sections[5 * i + 4], s.a2, "cb.a2", A, N, D, O, i);
        same(C::pole_radius[i], t.pole_radius[i], "cb.r", A, N, D, O, i);
    }
}
template <typename C, typename T>
void fir_fields(const T& t, const char* w, int A, int N, int D, int O) {
    same_i(C::order, t.order, w, A, N, D, O);
    same(C::stop_edge, t.stop_edge, w, A, N, D, O, 0);
    same(C::ripple_db, t.ripple_db, w, A, N, D, O, 1);
    same(C::stopband_db, t.stopband_db, w, A, N, D, O, 2);
    same_i(long(C::taps.size()), long(t.taps.size()), w, A, N, D, O);
    for (std::size_t i = 0; i < t.taps.size(); ++i)
        same(C::taps[i], t.taps[i], w, A, N, D, O, 100 + i);
}
template <int A, int N, int D, int O>
void fir() {
    fir_fields<catenae::guard_band_fir_design<A, N, D, O>>(tap::dsp::k_guard_band_fir<A, N, D, O>, "fir", A, N, D, O);
}
template <int A, int N, int D, int O>
void fir15() {
    fir_fields<catenae::guard_band_fir_q15_design<A, N, D, O>>(tap::dsp::k_guard_band_fir_q15<A, N, D, O>, "fir15", A,
                                                               N, D, O);
}

int main() {
    prof<70, 1, 3>();
    prof<70, 3, 8>();
    prof<70, 19, 48>();
    prof<120, 5, 12>();
    cb<70, 1, 3, 5>();
    cb<70, 1, 3, 7>();
    cb<70, 3, 8, 7>();
    cb<70, 19, 48, 7>();
    cb<120, 5, 12, 7>();
    cb<120, 5, 12, 11>();
    fir<70, 1, 3, 5>();
    fir<70, 1, 3, 7>();
    fir<70, 3, 8, 7>();
    fir<70, 19, 48, 7>();
    fir<120, 5, 12, 7>();
    fir<120, 5, 12, 11>();
    fir15<70, 1, 3, 5>();
    fir15<70, 1, 3, 7>();
    fir15<70, 3, 8, 7>();
    fir15<70, 19, 48, 7>();
    std::printf("%d values checked, %d differ\n", checked, bad);
    return bad != 0;
}
