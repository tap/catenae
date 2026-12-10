/// @file limit.cpp
/// The Limit of docs/design/control.md 6.9: the library's svf designed at a corner against the
/// skeleton's controlled stage with a control held at that corner, g by the fit. One section, a
/// low-pass unless a row says otherwise, under a sine at the corner of 0.9 of full scale over the
/// larger of Q and 1: a low-pass's output then peaks at 0.9, or at 0.636 at Q 0.7071. What the
/// document quotes as `limit`. Throwaway.
//
// Copyright 2026 Timothy Place
//
//   cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
//   build-control/limit

#include <cmath>
#include <cstdio>
#include <vector>

#include "catenae/chain.h"
#include "catenae/svf.h"
#include "control_sketch.h"

namespace {

template <typename S>
using control_of = typename sketch::controlled<S, 1, 1>::control_type;

/// The control for a corner, a float in cycles per sample: twice it, rounded to the word in fixed point.
template <typename S>
control_of<S> control_at(float corner) {
    if constexpr (catenae::format_traits<S>::is_fixed_point) {
        return static_cast<control_of<S>>(std::llround(2.0 * static_cast<double>(corner) * 2147483648.0));
    }
    else {
        return 2.0f * corner;
    }
}

/// The corner, in cycles per sample, of a g in the design's word.
template <typename S>
double corner_of(double g) {
    return std::atan(catenae::format_traits<S>::is_fixed_point ? g / 67108864.0 : g) / 3.141592653589793;
}

/// `away` frames into the run the control leaves its corner for 64 frames, an octave down and back, where it is not 0.
template <typename S>
void one(const char* format, float corner, float q, std::size_t away = 0,
         catenae::svf_response response = catenae::svf_response::lowpass, const char* name = "") {
    using value   = catenae::storage_t<S>;
    using filter  = sketch::controlled<S, 1, 1>;
    using control = control_of<S>;
    constexpr bool fixed = catenae::format_traits<S>::is_fixed_point;
    const auto made = catenae::svf<S, 1, 1>::make(catenae::svf_spec<S>{}.with_response(response).with_frequency(corner).with_q(q));
    if (!made) {
        std::printf("  %-5s corner %-12.9g Q %-6g make() refused\n", format, static_cast<double>(corner), static_cast<double>(q));
        return;
    }
    // Twelve time constants of the resonance, so the run has settled; forty where the control
    // leaves and returns, so that what is left is not the excursion's own ringing.
    const double constants = away != 0 ? 40.0 : 12.0;
    const auto frames = static_cast<std::size_t>(std::fmin(6.0e6, std::fmax(20000.0, constants * static_cast<double>(q) / (3.14159 * static_cast<double>(corner)))));
    const double       full = fixed ? std::ldexp(1.0, 8 * static_cast<int>(sizeof(value)) - 1) : 1.0;
    std::vector<value> x(frames), y(frames), z(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const double v = 0.9 / std::fmax(static_cast<double>(q), 1.0) * std::sin(6.283185307179586 * static_cast<double>(corner) * static_cast<double>(i));
        x[i]           = fixed ? static_cast<value>(std::llround(v * full)) : static_cast<value>(v);
    }
    auto path = catenae::chain(*made);
    static catenae::memory_of<decltype(path)> memory{};
    memory = {};
    path.reset(memory.state);
    static_cast<void>(path.process(memory, catenae::span<const value>(x.data(), frames), catenae::span<value>(y.data(), frames)));
    const control c    = control_at<S>(corner);
    const control low  = fixed ? static_cast<control>(429497) : static_cast<control>(0.0002f);
    const control high = fixed ? static_cast<control>(2104534016) : static_cast<control>(0.9998f);
    const filter                  f{made->design().rows(), low, high};
    static typename filter::state st{};
    f.reset(st);
    std::vector<control> held(frames, c);
    if (away != 0) {
        for (std::size_t i = 0; i < 64; ++i) {
            const double bend = std::exp2(-std::sin(3.141592653589793 * static_cast<double>(i + 1) / 65.0));
            held[away + i]    = fixed ? static_cast<control>(std::llround(static_cast<double>(c) * bend))
                                      : static_cast<control>(static_cast<double>(c) * bend);
        }
    }
    f.template run<sketch::how::fit>(st, x.data(), held.data(), z.data(), frames);
    double apart = 0.0, peak = 0.0;
    for (std::size_t i = frames - static_cast<std::size_t>(static_cast<double>(frames) * 2.0 / constants); i < frames; ++i) { // the last two time constants
        apart = std::fmax(apart, std::fabs(static_cast<double>(y[i]) - static_cast<double>(z[i])));
        peak  = std::fmax(peak, std::fabs(static_cast<double>(y[i])));
    }
    const double designed = static_cast<double>(made->design().rows()[0][0]);
    const double fitted   = static_cast<double>(f.template g_of<sketch::how::fit>(c));
    const double cents    = 1200.0 * std::log2(corner_of<S>(fitted) / corner_of<S>(designed));
    std::printf("  %-5s %scorner %-12.9g Q %-6g%s g designed %.9g, fitted %.9g, the corner %+.2e cents; ", format, name,
                static_cast<double>(corner), static_cast<double>(q), away != 0 ? " (the control away and back)" : "", designed,
                fitted, cents);
    if (away != 0) {
        f.reset(st);
        const auto designed_a1 = static_cast<double>(st.derived[0][0]);
        f.template run<sketch::how::fit>(st, x.data(), held.data(), z.data(), frames);
        std::printf("a1 designed %.10g, after the return %.10g; ", designed_a1, static_cast<double>(st.derived[0][0]));
    }
    if (apart > 0.0) {
        const double input = 0.9 / std::fmax(static_cast<double>(q), 1.0) * full;
        std::printf("the outputs apart by at most %.4g%s (%.1f dB of the output's peak, %.3f of full scale, and %.1f dB "
                    "of the input's, %.4f)\n",
                    apart, fixed ? " of the last bit" : "", 20.0 * std::log10(apart / peak), peak / full,
                    20.0 * std::log10(apart / input), input / full);
    }
    else {
        std::printf("the same output\n");
    }
}

/// The first float corner at or above `from` at which the fit's word is not the designer's, which
/// is tan in float of the corner, by its reciprocal above a quarter of the rate, rounded to Q5.26.
template <typename S>
float differing(float from) {
    for (float f = from;; f = std::nextafterf(f, 1.0f)) {
        const double his = std::nearbyint(static_cast<double>(sketch::tan_g(2.0f * f)) * 67108864.0);
        if (static_cast<double>(sketch::fit_g_q26(control_at<S>(f))) != his) {
            return f;
        }
    }
}

} // namespace

int main() {
    std::setvbuf(stdout, nullptr, _IOLBF, 0);
    std::printf("== limit: a control held at a design's corner, where the fit's word is the designer's\n");
    for (const float corner : {1e-4f, 0.01f, 0.1f}) {
        for (const float q : {0.7071f, 100.0f}) {
            one<catenae::q31>("q31", corner, q);
        }
    }
    one<catenae::q15>("q15", 1e-4f, 30.0f);
    one<catenae::q15>("q15", 0.1f, 0.7071f);
    std::printf("== limit: at the first float corner above each of these where the two words differ\n");
    for (const float from : {1e-4f, 0.001f, 0.01f, 0.1f, 0.4f, 0.489f}) {
        const float corner = differing<catenae::q31>(from);
        for (const float q : {0.7071f, 10.0f, 100.0f}) {
            one<catenae::q31>("q31", corner, q);
        }
    }
    for (const float q : {10.0f, 30.0f}) {
        one<catenae::q15>("q15", differing<catenae::q15>(1e-4f), q);
        one<catenae::q15>("q15", differing<catenae::q15>(0.1f), q);
    }
    std::printf("== limit: the same, by response: against the output's peak the figure is the response's own; against the input's it is not\n");
    using r = catenae::svf_response;
    for (const float from : {1e-4f, 0.1f}) {
        const float corner = differing<catenae::q31>(from);
        for (const float q : {10.0f, 100.0f}) {
            one<catenae::q31>("q31", corner, q, 0, r::lowpass, "low-pass ");
            one<catenae::q31>("q31", corner, q, 0, r::bandpass, "band-pass ");
            one<catenae::q31>("q31", corner, q, 0, r::allpass, "all-pass ");
            one<catenae::q31>("q31", corner, q, 0, r::notch, "notch ");
        }
    }
    std::printf("== limit: in float\n");
    for (const float corner : {1e-4f, 0.01f, 0.1f, 0.4f, 0.4998f}) {
        for (const float q : {0.7071f, 10.0f, 100.0f}) {
            one<float>("float", corner, q);
        }
    }
    std::printf("== limit: the control an octave away for 64 frames early in the run, and back: the return is a jump, which takes\n"
                "   the quotient, so a1 is the designed word again; these runs show a held control after a movement, and not the\n"
                "   Newton steps' word, which the cases below them measure\n");
    for (const float corner : {1e-4f, 0.01f, 0.1f}) {
        one<catenae::q31>("q31", corner, 100.0f, 1000);
    }
    one<catenae::q15>("q15", 0.1f, 0.7071f, 1000);
    // What a returning control leaves in a1: two Newton steps toward the divisor it returns to, from
    // the a1 of a divisor up to 1/256 away, against the quotient's word, which is the designer's.
    std::printf("== limit: a1 by two Newton steps from a neighbouring divisor's, against the quotient's own word\n");
    namespace cd = catenae::detail;
    std::uint64_t pairs = 0, differ = 0, furthest = 0;
    long double   below = 0.0L, above = 0.0L; // of the true quotient 2^82 / d, in Q1.30's last bits
    for (int i = 0; i <= 2000; ++i) {
        const auto g = static_cast<std::int32_t>(21083.0 * std::pow(2135440703.0 / 21083.0, i / 2000.0));
        for (int j = 0; j <= 32; ++j) {
            const auto k = static_cast<std::int32_t>(67108864.0 * 0.01 * std::pow(200.0, j / 32.0)); // 1/Q from 0.01 to 2
            const std::uint64_t d    = cd::svf_divisor(g, k);
            const std::uint32_t his  = cd::svf_reciprocal(d);
            for (const std::uint64_t part : {257u, 512u, 4096u, 1u << 20u}) {
                for (const std::uint64_t from : {d - d / part, d + d / part}) {
                    const std::uint32_t mine = cd::svf_newton(cd::svf_newton(cd::svf_reciprocal(from), d), d);
                    const std::uint64_t gap  = mine > his ? mine - his : his - mine;
                    const unsigned __int128 one  = static_cast<unsigned __int128>(1) << 82u;
                    const long double       true_quotient =
                        static_cast<long double>(static_cast<std::uint64_t>(one / d))
                        + static_cast<long double>(static_cast<std::uint64_t>(one % d)) / static_cast<long double>(d);
                    below = std::fmax(below, true_quotient - static_cast<long double>(mine));
                    above = std::fmax(above, static_cast<long double>(mine) - true_quotient);
                    ++pairs;
                    differ   += gap != 0u ? 1u : 0u;
                    furthest  = gap > furthest ? gap : furthest;
                }
            }
        }
    }
    std::printf("  %llu cases (2,001 words of g by 33 of k, from eight neighbours each): another word at %llu, at most %llu of Q1.30's last bit away\n",
                static_cast<unsigned long long>(pairs), static_cast<unsigned long long>(differ),
                static_cast<unsigned long long>(furthest));
    std::printf("  against the true quotient 2^82 / d: below it by at most %.3Lf of the last bit, above it by at most %.3Lf\n", below, above);
    return 0;
}
