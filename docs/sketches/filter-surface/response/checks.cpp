// Copyright 2026 Timothy Place
//
// checks.cpp: what the first sketch's review asked of the reader, each as a line of numbers.
//   1 a state-variable high-pass at DC and near it, and a notch at its centre, against the biquad's delay,
//     in float, double, q15, q31 and Q4.27;
//   2 a zero on the unit circle: notches at their centres and at 1/8, a 64-tap mean and a comb;
//   3 any finite frequency folded onto 0 to 1/2;
//   4 gain_design, fir_design, fft_fir_design between its bins, and a controlled filter at a control.
// Compiled with -DSWAPPED it must not compile (a control taken for a frequency); with -DNOT_FINITE it
// reads a frequency that is not a number and stops in the handler.
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <limits>

#include "catenae/response.h"
using namespace catenae;

template <typename S>
const char* name() {
    return std::is_same<S, float>::value    ? "float"
           : std::is_same<S, double>::value ? "double"
           : std::is_same<S, q15>::value    ? "q15"
           : std::is_same<S, q31>::value    ? "q31"
                                            : "q4_27";
}

// 1. The svf's delay where its numerator is 0, beside the biquad of the same spec in double.
template <typename S>
void nulls() {
    using real = typename svf_spec<S>::real;
    for (double fc : {0.002, 0.02, 0.2}) {
        const auto hp = svf_design<S, 1>::from_spec(
            svf_spec<S>{}.with_response(svf_response::highpass).with_frequency(static_cast<real>(fc)));
        const auto nt = svf_design<S, 1>::from_spec(
            svf_spec<S>{}.with_response(svf_response::notch).with_frequency(static_cast<real>(fc)));
        const auto bh =
            *biquad_design<double, 1>::from_spec(biquad_spec{}.with_response(biquad_response::highpass).with_frequency(fc));
        const auto bn =
            *biquad_design<double, 1>::from_spec(biquad_spec{}.with_response(biquad_response::notch).with_frequency(fc));
        if (!hp || !nt) {
            std::printf("%-6s fc %-5g refused\n", name<S>(), fc);
            continue;
        }
        std::printf("%-6s fc %-5g high-pass delay at 0: %.6g (biquad %.6g); at 1e-6: %.6g (%.6g); at fc/10: %.6g (%.6g)"
                    " | gain at 0: %g\n",
                    name<S>(), fc, static_cast<double>(group_delay_at(*hp, real{0})), group_delay_at(bh, 0.0),
                    static_cast<double>(group_delay_at(*hp, static_cast<real>(1e-6))), group_delay_at(bh, 1e-6),
                    static_cast<double>(group_delay_at(*hp, static_cast<real>(fc / 10))), group_delay_at(bh, fc / 10),
                    static_cast<double>(response_at(*hp, real{0}).re));
        const real at = static_cast<real>(fc);
        std::printf("%-6s fc %-5g notch delay at its centre: %.6g (biquad %.6g); a part in 1000 above: %.6g (%.6g)"
                    " | gain at centre: %.3g\n",
                    name<S>(), fc, static_cast<double>(group_delay_at(*nt, at)), group_delay_at(bn, static_cast<double>(at)),
                    static_cast<double>(group_delay_at(*nt, at * static_cast<real>(1.001))),
                    group_delay_at(bn, static_cast<double>(at) * 1.001),
                    static_cast<double>(std::hypot(response_at(*nt, at).re, response_at(*nt, at).im)));
    }
}

// 2. Zeros on the circle.
template <typename R>
void zeros() {
    const char* r = sizeof(R) == 4 ? "float " : "double";
    for (double fc : {0.01, 0.03, 0.1, 0.125, 0.13, 0.2, 0.25}) {
        const auto b = *biquad_design<R, 1>::from_spec(biquad_spec{}.with_response(biquad_response::notch).with_frequency(fc));
        std::printf("%s biquad notch at %-5g, read at its centre: delay %.6g, |H| %.3g\n", r, fc,
                    static_cast<double>(group_delay_at(b, static_cast<R>(fc))),
                    static_cast<double>(std::hypot(response_at(b, static_cast<R>(fc)).re, response_at(b, static_cast<R>(fc)).im)));
    }
    // A notch a caller writes whose b0 and b2 differ by one unit in the last place: its zeros are a hair off the circle.
    {
        const auto good = *biquad_design<R, 1>::from_spec(biquad_spec{}.with_response(biquad_response::notch).with_frequency(0.1));
        auto       rows = good.table();
        rows[0][2]      = std::nextafter(rows[0][2], R{2});
        const auto off  = biquad_design<R, 1>::from_table(rows, good.numbers());
        std::printf("%s the same at 0.1 with b2 one unit in the last place up: delay at centre %.6g, at 0.1001 %.6g\n", r,
                    static_cast<double>(group_delay_at(off, static_cast<R>(0.1))),
                    static_cast<double>(group_delay_at(off, static_cast<R>(0.1001))));
    }
    // A mean of 64 taps, and a comb of two taps 16 apart: delay 31.5 and 8 everywhere, their zeros included.
    std::array<R, 64> mean{};
    for (R& t : mean) {
        t = R{1} / R{64};
    }
    std::array<R, 17> comb{};
    comb[0] = comb[16] = static_cast<R>(0.5);
    const auto m = fir_design<R, 64, fir_phase::any>::from_table(mean, stage_latency{31.5f, 0.0f});
    const auto c = fir_design<R, 17, fir_phase::any>::from_table(comb, stage_latency{8.0f, 0.0f});
    for (double f : {0.0, 1.0 / 64, 2.0 / 64, 0.02, 0.25, 0.5}) {
        const auto h = response_at(m, static_cast<R>(f));
        std::printf("%s mean of 64 at %-8g: |H| %.3g delay %.6g\n", r, f, static_cast<double>(std::hypot(h.re, h.im)),
                    static_cast<double>(group_delay_at(m, static_cast<R>(f))));
    }
    for (double f : {0.0, 1.0 / 32, 3.0 / 32, 0.1, 0.5}) {
        const auto h = response_at(c, static_cast<R>(f));
        std::printf("%s comb of 16 at %-8g: |H| %.3g delay %.6g\n", r, f, static_cast<double>(std::hypot(h.re, h.im)),
                    static_cast<double>(group_delay_at(c, static_cast<R>(f))));
    }
    // Two zeros at Nyquist: (1 + z^-1)^2 / 4, delay 1.
    const auto two = fir_design<R, 3, fir_phase::any>::from_table({R(0.25), R(0.5), R(0.25)}, stage_latency{1.0f, 0.0f});
    std::printf("%s (1 + z^-1)^2 / 4 at Nyquist: delay %.6g\n", r, static_cast<double>(group_delay_at(two, static_cast<R>(0.5))));
}

// 3. Folding.
void folds() {
    const auto d = *biquad_design<float, 1>::from_spec(biquad_spec{}.with_response(biquad_response::peaking).with_gain_db(6));
    const auto p = [&](float f) {
        return static_cast<double>(response_at(d, f).re);
    };
    const float end = std::exp(std::log(20.f) + (std::log(22050.f) - std::log(20.f)) * 1.0f) / 44100.f;
    std::printf("fold: the sweep's end %.9g reads %.9g, 0.49999988 reads %.9g\n", static_cast<double>(end), p(end), p(0.49999988f));
    std::printf("fold: 0.6 %.9g and 0.4 %.9g; -0.02 %.9g and 0.02 %.9g; 3.25 %.9g and 0.25 %.9g; 1e30 %.9g and 0 %.9g;"
                " 16777216 %.9g\n",
                p(0.6f), p(0.4f), p(-0.02f), p(0.02f), p(3.25f), p(0.25f), p(1e30f), p(0.0f), p(16777216.0f));
    const auto dd = *biquad_design<double, 1>::from_spec(biquad_spec{}.with_response(biquad_response::peaking).with_gain_db(6));
    std::printf("fold in double: 1000000.02 %.12g and 0.02 %.12g; 1e300 %.9g\n", response_at(dd, 1000000.02).re,
                response_at(dd, 0.02).re, response_at(dd, 1e300).re);
}

// 4. The other designs.
void others() {
    constexpr gain_design<float> half{0.5f, 0};
    constexpr gain_design<q31>   fixed{1 << 26, 0};
    static_assert(response_at(half, 0.1f).re == 0.5f && group_delay_at(half, 0.1f) == 0.0f);
    static_assert(response_at(fixed, 0.1).re == 0.5);
    std::printf("gain: float level 0.5 reads %g, q31 level 2^26 (Q4.27) reads %g\n",
                static_cast<double>(response_at(half, 0.3f).re), response_at(fixed, 0.3).re);
    // A linear-phase design, and a fixed one.
    const auto lp = *fir_design<float, 63>::from_spec(fir_lowpass{}); // a Kaiser low-pass
    const auto lq = *fir_design<q15, 63>::from_spec(fir_lowpass{});
    std::printf("fir: 63 float taps at DC %.7f, q15 %.7f; delay %g\n", static_cast<double>(response_at(lp, 0.0f).re),
                static_cast<double>(response_at(lq, 0.0f).re), static_cast<double>(group_delay_at(lp, 0.1f)));
    // An FFT FIR between its bins, against its taps' own sum in long double.
    for (int pass = 0; pass < 2; ++pass) {
        constexpr std::size_t T = 101, H = 128;
        using D = fft_fir_design<double, T, H, fir_phase::any>;
        using F = fft_fir_design<float, T, H, fir_phase::any>;
        static std::array<double, T> taps;
        static std::array<float, T>  tapsf;
        for (std::size_t i = 0; i < T; ++i) {
            taps[i]  = std::sin(static_cast<double>(i) * 1.7 + .3) * std::exp(-static_cast<double>(i) / 20) / 8;
            tapsf[i] = static_cast<float>(taps[i]);
        }
        static std::array<D::bin_type, D::bins>                  table;
        static std::array<F::bin_type, F::bins>                  tablef;
        static std::array<complex<double>, D::workspace_size>    ws;
        const auto dd = D::from_taps(D::taps_type::from_table(taps, stage_latency{0.0f, 0.0f}), table, ws);
        const auto df = F::from_taps(F::taps_type::from_table(tapsf, stage_latency{0.0f, 0.0f}), tablef, ws);
        double     worst = 0, worstf = 0, at_bins = 0;
        const int  n = pass == 0 ? 997 : 257;
        for (int i = 0; i < n; ++i) {
            const double                    f = pass == 0 ? 0.5 * i / 996 : static_cast<double>(i) / 256 * (i > 128 ? 0 : 1) + 1e-9 * (i % 3);
            std::complex<long double>       h = 0, hf = 0;
            const std::complex<long double> z = std::polar(1.0L, -2 * 3.14159265358979323846264338L * static_cast<long double>(f));
            const std::complex<long double> zf =
                std::polar(1.0L, -2 * 3.14159265358979323846264338L * static_cast<long double>(static_cast<float>(f)));
            for (std::size_t k = T; k-- > 0;) {
                h  = h * z + static_cast<long double>(taps[k]);
                hf = hf * zf + static_cast<long double>(tapsf[k]);
            }
            const auto y  = response_at(*dd, f);
            const auto yf = response_at(*df, static_cast<float>(f));
            worst  = std::fmax(worst, static_cast<double>(std::abs(std::complex<long double>(y.re, y.im) - h)));
            worstf = std::fmax(worstf, static_cast<double>(std::abs(std::complex<long double>(yf.re, yf.im) - hf)));
            (void)at_bins;
        }
        std::printf("fft_fir of 101 taps, hop 128, %s: largest |dH| from the taps' own sum, double %.3g, float %.3g\n",
                    pass == 0 ? "997 frequencies" : "at and beside its bins", worst, worstf);
    }
    // A controlled filter read at a control.
    const auto c = svf_controlled_design<float, 1>::from_spec(svf_spec<float>{}, svf_control_range<float>{0.001f, 0.4f});
    const auto q = svf_controlled_design<q31, 1>::from_spec(svf_spec<q31>{}, svf_control_range<q31>{0.001f, 0.4f});
    if (c && q) {
        const auto a = response_at(*c, at_control(0.1f), 0.02f);
        const auto b = response_at(*c, at_control(0.02f), 0.1f);
        const auto w = response_at(*q, at_control(std::int32_t{214748365}), 0.02f); // 0.1 in q31
        std::printf("controlled low-pass: control 0.1 read at 0.02: |H| %.4f, delay %.4f; control 0.02 read at 0.1: |H| %.4f;"
                    " q31 at control 0.1 read at 0.02: |H| %.4f\n",
                    static_cast<double>(std::hypot(a.re, a.im)), static_cast<double>(group_delay_at(*c, at_control(0.1f), 0.02f)),
                    static_cast<double>(std::hypot(b.re, b.im)), static_cast<double>(std::hypot(w.re, w.im)));
#ifdef SWAPPED
        (void)response_at(*c, 0.1f, 0.02f);
#endif
    }
    // A ramped design answers by its goal.
    const auto r = ramped_biquad_design<float, 1>::from_spec(biquad_spec{}, 480);
    if (r) {
        std::printf("ramped: %.9g, delay %.9g\n", static_cast<double>(response_at(*r, .02f).re),
                    static_cast<double>(group_delay_at(*r, .02f)));
    }
}

int main() {
    nulls<float>();
    nulls<double>();
    nulls<q31>();
    nulls<q4_27>();
    nulls<q15>();
    zeros<float>();
    zeros<double>();
    folds();
    others();
#ifdef NOT_FINITE
    const auto d = *biquad_design<float, 1>::from_spec(biquad_spec{});
    std::fflush(stdout);
    std::printf("%g\n", static_cast<double>(response_at(d, std::numeric_limits<float>::quiet_NaN()).re));
#endif
}
