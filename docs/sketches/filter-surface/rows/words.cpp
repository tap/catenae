// Copyright 2026 Timothy Place
//
// words.cpp: the Q2.30 words of a low-pass and a high-pass, from rows and from the cookbook's spec, and the
// reader's delay of each at the frequency its two zeros are at, with the gain there.
#include "rows_support.h"

template <typename S>
void show(const char* name, const expected<biquad_design<S>, status>& d, double at) {
    if (!d) {
        std::printf("%-44s %s\n", name, said(d));
        return;
    }
    const auto& w = d->table()[0];
    std::printf("%-44s b0 %lld b1 %lld b2 %lld: b0 - b2 = %lld, b0 %+lld b1 + b2 = %lld; delay at %.1f %.6g, gain there %.3g; latency {%.6g, %.6g}\n",
                name, (long long)w[0], (long long)w[1], (long long)w[2], (long long)w[0] - (long long)w[2], at > 0 ? -1LL : 1LL,
                at > 0 ? (long long)w[0] - (long long)w[1] + (long long)w[2] : (long long)w[0] + (long long)w[1] + (long long)w[2],
                at, group_delay_at(*d, at), std::abs(std::complex<double>(response_at(*d, at).re, response_at(*d, at).im)),
                double(d->latency().nominal), double(d->latency().deviation));
}
int main() {
    const auto E = latency_band::everywhere, P = latency_band::passband;
    for (double f : {0.05, 0.01, 0.2}) {
        char n[80];
        std::snprintf(n, 80, "q31 rows, low-pass %.2f, everywhere, at DC", f);
        show<q31>(n, biquad_design<q31>::from_spec(biquad_rows<1>{{{lowpass(f, 0.7071)}}, 0.0, E}), 0.5);
        std::snprintf(n, 80, "q31 rows, low-pass %.2f, passband, at DC", f);
        show<q31>(n, biquad_design<q31>::from_spec(biquad_rows<1>{{{lowpass(f, 0.7071)}}, 0.0, P}), 0.5);
        std::snprintf(n, 80, "q31 spec, low-pass %.2f", f);
        show<q31>(n, biquad_design<q31>::from_spec(biquad_spec{biquad_response::lowpass, f, 0.7071, 0.0}), 0.5);
        std::snprintf(n, 80, "q31 rows, high-pass %.2f, everywhere, Nyquist", f);
        show<q31>(n, biquad_design<q31>::from_spec(biquad_rows<1>{{{highpass(f, 0.7071)}}, 0.5, E}), 0.0);
        std::snprintf(n, 80, "q15 rows, low-pass %.2f, everywhere, at DC", f);
        show<q15>(n, biquad_design<q15>::from_spec(biquad_rows<1>{{{lowpass(f, 0.7071)}}, 0.0, E}), 0.5);
    }
}
