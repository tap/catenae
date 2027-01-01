// Copyright 2026 Timothy Place
//
// circle.cpp: rows whose zeros are on the unit circle, read at the zero and over every point. For each
// design: its stated latency; whether the nominal is the one reader's delay of the held words at the
// reference, the same bits (group_delay_at in the designer's type); the limit of the given rows' delay at
// the reference, in long double, a millionth of the rate either side; and the largest departure from that
// limit over 20,000 points that are no zero.
#include "rows_support.h"

template <std::size_t K>
double limit_at(const std::array<row5, K>& r, double f) {
    const double lo = f - 1e-6 < 0 ? f + 1e-6 : f - 1e-6, hi = f + 1e-6 > 0.5 ? f - 1e-6 : f + 1e-6;
    return 0.5 * (delay_at(r, lo) + delay_at(r, hi));
}
template <typename S, std::size_t K>
void biquads(const char* format, const char* name, const std::array<row5, K>& r, double ref, latency_band band) {
    const auto d = biquad_design<S, K>::from_spec(biquad_rows<K>{r, ref, band});
    if (!d) {
        std::printf("biquad %-6s %-38s at %-7.5g %s\n", format, name, ref, said(d));
        return;
    }
    const float  read  = static_cast<float>(group_delay_at(*d, ref));
    const double limit = limit_at(r, ref);
    std::printf("biquad %-6s %-38s at %-7.5g %-10s {%.7g, %.7g}  reader's %s  rows' limit %.7g, dense %.7g\n", format,
                name, ref, band == latency_band::everywhere ? "everywhere" : "passband", double(d->latency().nominal),
                double(d->latency().deviation), same_bits(read, d->latency().nominal) ? "same bits" : "DIFFERS", limit,
                dense_deviation(r, limit, band == latency_band::everywhere ? 0.0 : 0.7015625));
}
template <typename S, std::size_t K>
void svfs(const char* format, const char* name, const std::array<row5, K>& b, double ref, latency_band band) {
    using real = typename svf_rows<S, K>::real;
    std::array<row5, K> v{};
    for (std::size_t s = 0; s < K; ++s) v[s] = as_svf(b[s]);
    const auto d = svf_design<S, K>::from_spec(svf_rows<S, K>{cast_rows<real>(v), real(ref), band, 0});
    if (!d) {
        std::printf("svf    %-6s %-38s at %-7.5g %s\n", format, name, ref, said(d));
        return;
    }
    const float  read  = static_cast<float>(group_delay_at(*d, real(ref)));
    const double limit = limit_at(b, ref);
    std::printf("svf    %-6s %-38s at %-7.5g %-10s {%.7g, %.7g}  reader's %s  rows' limit %.7g, dense %.7g\n", format,
                name, ref, band == latency_band::everywhere ? "everywhere" : "passband", double(d->latency().nominal),
                double(d->latency().deviation), same_bits(read, d->latency().nominal) ? "same bits" : "DIFFERS", limit,
                dense_deviation(b, limit, band == latency_band::everywhere ? 0.0 : 0.7015625));
}
template <typename S>
void all(const char* format) {
    const auto E = latency_band::everywhere, P = latency_band::passband;
    char       n[80];
    for (double f : {0.01, 0.03, 0.1, 0.125, 0.2}) {
        std::snprintf(n, 80, "notch Q 1 at %.3g, read at its centre", f);
        biquads<S, 1>(format, n, {{notch(f, 1)}}, f, P);
        biquads<S, 1>(format, n, {{notch(f, 1)}}, f, E);
        svfs<S, 1>(format, n, {{notch(f, 1)}}, f, E);
    }
    biquads<S, 1>(format, "notch Q 1 at 1/8, read at DC", {{notch(0.125, 1)}}, 0.0, E);
    biquads<S, 1>(format, "notch Q 1 at 1/8, read at DC", {{notch(0.125, 1)}}, 0.0, P);
    svfs<S, 1>(format, "notch Q 1 at 1/8, read at DC", {{notch(0.125, 1)}}, 0.0, E);
    biquads<S, 1>(format, "notch Q 8 at 1/4, read at DC", {{notch(0.25, 8)}}, 0.0, E);
    svfs<S, 1>(format, "notch Q 8 at 1/4, read at DC", {{notch(0.25, 8)}}, 0.0, E);
    // Zeros on the scan's own points: DC, Nyquist and a quarter of the rate.
    biquads<S, 1>(format, "high-pass 0.05 (zeros at DC), at DC", {{highpass(0.05, 0.7071)}}, 0.0, E);
    biquads<S, 1>(format, "high-pass 0.05, at Nyquist", {{highpass(0.05, 0.7071)}}, 0.5, E);
    biquads<S, 1>(format, "low-pass 0.05 (zeros at Nyquist), there", {{lowpass(0.05, 0.7071)}}, 0.5, E);
    biquads<S, 1>(format, "low-pass 0.05, at DC", {{lowpass(0.05, 0.7071)}}, 0.0, E);
    svfs<S, 1>(format, "high-pass 0.05 (zeros at DC), at DC", {{highpass(0.05, 0.7071)}}, 0.0, E);
    svfs<S, 1>(format, "low-pass 0.05 (zeros at Nyquist), there", {{lowpass(0.05, 0.7071)}}, 0.5, E);
    biquads<S, 1>(format, "(1 + z^-2) / 2, read at 1/4", {{{0.5, 0, 0.5, 0, 0}}}, 0.25, E);
    biquads<S, 1>(format, "(1 - z^-1) / 2, read at DC", {{{0.5, -0.5, 0, 0, 0}}}, 0.0, E);
    biquads<S, 1>(format, "(1 + z^-1) / 2, read at Nyquist", {{{0.5, 0.5, 0, 0, 0}}}, 0.5, E);
    biquads<S, 2>(format, "two notches, 1/8 and 1/4, at 1/8", {{notch(0.125, 2), notch(0.25, 2)}}, 0.125, E);
}
int main() {
    all<double>("f64");
    all<float>("f32");
    all<q31>("q31");
    all<q15>("q15");
}
