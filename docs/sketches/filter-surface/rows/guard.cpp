// Copyright 2026 Timothy Place
//
// guard.cpp: the two forms of a biquad rows' low-frequency guard, measured with no guard compiled in
// (-DSKETCH_ROWS_GUARD=0), so that every design is made and both forms are asked of it.
//
// Form 1, the poles' corner against min_frequency<S>, in two readings of "real poles apart":
//   1p  every row by tan^2(pi f) = (1 + a1 + a2) / (1 - a1 + a2), which for two real poles is the product
//       of their tangents (and for one, its tangent over 1);
//   1s  a complex pair by that, each real pole by its own tangent.
// Form 2, the held words' gain against the rows', in dB, at DC, at Nyquist and at each section's corner
// (detail::rows_words_apart), against a bound.
// Beside them, what neither form sees: the largest difference of the two gains over 2,000 frequencies from
// 1e-6 to 0.4999, where the rows' gain is at least a 1,000th of its largest ("dense").
//
// Part A is the review's cases; part B every design from_spec() makes over a grid of the cookbook's specs,
// the Butterworths and the K-weighting, its rows the double design's, given to S.
#include "catenae/loudness_design.h"
#include "rows_support.h"

template <std::size_t K>
double plain_gain(const std::array<row5, K>& r, double f) {
    const std::complex<double> z = std::polar(1.0, -2 * k_pi * f), z2 = z * z;
    std::complex<double>       h = 1;
    for (const row5& c : r) h *= (c[0] + c[1] * z + c[2] * z2) / (1.0 + c[3] * z + c[4] * z2);
    return std::abs(h);
}
template <std::size_t K>
double dense_apart(const std::array<row5, K>& given, const std::array<row5, K>& held, double scale) {
    static double freq[2000];
    if (freq[0] == 0)
        for (int i = 0; i < 2000; ++i) freq[i] = std::pow(10.0, -6 + (std::log10(0.4999) + 6) * i / 1999.0);
    double want[2000], most = 0, apart = 0;
    for (int i = 0; i < 2000; ++i) most = std::fmax(most, want[i] = plain_gain(given, freq[i]));
    for (int i = 0; i < 2000; ++i)
        if (want[i] >= 1e-3 * most) apart = std::fmax(apart, std::fabs(20 * std::log10(plain_gain(held, freq[i]) * scale / want[i])));
    return apart;
}
struct corners { double product, strict; }; // the least corner, as a frequency, by each reading
template <std::size_t K>
corners least_corner(const std::array<row5, K>& r, bool top) {
    double p = 1e300, s = 1e300;
    for (const row5& c : r) {
        if (c[3] == 0 && c[4] == 0) continue;
        const long double a1 = top ? -c[3] : c[3], a2 = c[4], d0 = 1 + a1 + a2, d2 = 1 - a1 + a2, d1 = 2 * (1 - a2);
        const double      prod = static_cast<double>(std::sqrt(d0 / d2));
        double            own  = prod;
        if (a1 * a1 / 4 - a2 >= 0) own = static_cast<double>(a2 == 0 ? d0 / d2 : 2 * d0 / (d1 + std::sqrt(d1 * d1 - 4 * d0 * d2)));
        p = std::fmin(p, prod);
        s = std::fmin(s, own);
    }
    return {std::atan(p) / k_pi, std::atan(s) / k_pi};
}
struct verdict { bool made; double product, strict, form2, dense; };
template <typename S, std::size_t K>
verdict judge(const std::array<row5, K>& given, double ref, latency_band band) {
    const auto d = biquad_design<S, K>::from_spec(biquad_rows<K>{given, ref, band});
    const corners low = least_corner(given, false), high = least_corner(given, true);
    verdict v{d.has_value(), std::fmin(low.product, high.product), std::fmin(low.strict, high.strict), 0, 0};
    if (!d) return v;
    const auto                              held = held_rows(*d);
    std::array<detail::s_section<double>, K> s{};
    for (std::size_t i = 0; i < K; ++i) s[i] = detail::section_of<double>(d->table()[i]);
    v.form2 = detail::rows_words_apart(span<const detail::biquad_row<double>>(given), span<const detail::s_section<double>>(s), d->gain_shift());
    v.dense = dense_apart(given, held, std::ldexp(1.0, d->gain_shift()));
    return v;
}
template <typename S>
void show(const char* format, const char* name, const row5& r, double ref = 0.0) {
    const verdict v   = judge<S, 1>({{r}}, ref, latency_band::everywhere);
    const double  low = min_frequency<S> * 0.9990234375; // the guard's margin, a part in 1,024
    if (!v.made) {
        std::printf("A %-5s %-36s not made without a guard (unstable or out of range in the words); corner %.3g\n", format, name, v.product);
        return;
    }
    std::printf("A %-5s %-36s corner %.3g (own %.3g) of %.0e: 1p %-7s 1s %-7s | form 2 %7.3f dB: 0.1 %-7s 0.5 %-7s 1 %-7s | dense %7.3f dB\n",
                format, name, v.product, v.strict, low, v.product < low ? "refuses" : "keeps", v.strict < low ? "refuses" : "keeps", v.form2,
                v.form2 > 0.1 ? "refuses" : "keeps", v.form2 > 0.5 ? "refuses" : "keeps", v.form2 > 1 ? "refuses" : "keeps", v.dense);
}
struct tally {
    int    made = 0, product = 0, strict = 0, over[5] = {0, 0, 0, 0, 0}, unmade = 0;
    double form2 = 0, dense = 0, dense_kept[5] = {0, 0, 0, 0, 0}, least = 1;
    char   worst[96] = "", lost[96] = "";
};
constexpr double k_bounds[5] = {0.1, 0.25, 0.5, 1.0, 3.0};
template <typename S, std::size_t K>
void count(tally& t, const std::array<row5, K>& given, double ref, latency_band band, const char* what) {
    const verdict v = judge<S, K>(given, ref, band);
    if (!v.made) {
        ++t.unmade; // the spec's own design was made; the rows' was not, with no guard
        return;
    }
    ++t.made;
    const double low = min_frequency<S> * 0.9990234375;
    t.product += v.product < low;
    t.strict += v.strict < low;
    if (v.product < low && v.product / min_frequency<S> < t.least) {
        t.least = v.product / min_frequency<S>;
        std::snprintf(t.lost, 96, "%s", what);
    }
    for (int i = 0; i < 5; ++i) {
        t.over[i] += v.form2 > k_bounds[i];
        if (!(v.form2 > k_bounds[i])) t.dense_kept[i] = std::fmax(t.dense_kept[i], v.dense);
    }
    if (v.form2 > t.form2) std::snprintf(t.worst, 96, "%s", what);
    t.form2 = std::fmax(t.form2, v.form2);
    t.dense = std::fmax(t.dense, v.dense);
}
void print(const char* format, const char* family, const tally& t) {
    std::printf("B %-5s %-11s %5d made by its spec (rows not made: %d): form 1p refuses %d, 1s %d (lowest corner %.2f of the least: %s);"
                " form 2 past 0.1 dB %d, 0.25 %d, 0.5 %d, 1 %d, 3 %d; largest form 2 %.3f dB (%s), dense %.3f;"
                " dense among those kept at 0.1 %.3f, 0.25 %.3f, 0.5 %.3f, 1 %.3f\n",
                format, family, t.made, t.unmade, t.product, t.strict, t.least, t.lost, t.over[0], t.over[1], t.over[2], t.over[3], t.over[4],
                t.form2, t.worst, t.dense, t.dense_kept[0], t.dense_kept[1], t.dense_kept[2], t.dense_kept[3]);
}
template <typename S>
void today(const char* format) {
    const double m = min_frequency<S>;
    tally        cook, butter, kw;
    char         what[96];
    for (int r = 0; r < 9; ++r)
        for (double f : {m, 1.5 * m, 2 * m, 3 * m, 5 * m, 10 * m, 30 * m, 0.01, 0.05, 0.2, 0.4, 0.5 - 10 * m, 0.5 - 2 * m, 0.5 - m})
            for (double q : {0.1, 0.3, 0.7071067811865476, 2.0, 10.0, 40.0})
                for (double e : {-24.0, -12.0, -3.0, 0.0, 3.0, 12.0, 24.0}) {
                    const auto resp = static_cast<biquad_response>(r);
                    if (r < 6 && e != 0.0) continue;
                    const biquad_spec spec{resp, f, q, e};
                    if (!biquad_design<S>::from_spec(spec)) continue;
                    const auto gold = biquad_design<double>::from_spec(spec);
                    if (!gold) continue;
                    std::snprintf(what, 96, "response %d f %.3g Q %.3g %+g dB", r, f, q, e);
                    count<S, 1>(cook, gold->table(), resp == biquad_response::highpass ? 0.5 : 0.0, latency_band::everywhere, what);
                }
    for (double f : {m, 1.5 * m, 2 * m, 5 * m, 10 * m, 0.01, 0.05, 0.2, 0.4, 0.5 - 10 * m, 0.5 - m}) {
        std::snprintf(what, 96, "cutoff %.3g", f);
#define BUTTER(N)                                                                                                     \
    if (butterworth_design<S, N>::from_spec({f})) {                                                                   \
        const auto gold = butterworth_design<double, N>::from_spec({f});                                              \
        if (gold) count<S, N / 2>(butter, gold->table(), 0.0, latency_band::passband, what);                          \
    }
        BUTTER(2) BUTTER(4) BUTTER(8) BUTTER(12) BUTTER(16)
    }
    for (double rate : {8000.0, 16000.0, 32000.0, 44100.0, 48000.0, 96000.0, 192000.0, 384000.0}) {
        std::snprintf(what, 96, "rate %g", rate);
        if (!k_weighting_design<S>::from_spec(loudness_spec{rate})) continue;
        const auto gold = k_weighting_design<double>::from_spec(loudness_spec{rate});
        if (gold) count<S, 2>(kw, gold->table(), 0.0, latency_band::everywhere, what);
    }
    print(format, "cookbook", cook);
    print(format, "Butterworth", butter);
    print(format, "K-weighting", kw);
}
int main() {
    _mm_setcsr(_mm_getcsr() | 0x8040);
    char n[80];
    for (double f : {5e-4, 1e-4, 5e-5, 4e-5})
        for (double q : {0.7071, 2.0}) {
            std::snprintf(n, 80, "bell +6 f %.2g Q %.2g", f, q);
            show<float>("f32", n, bell(f, q, 6));
            std::snprintf(n, 80, "low shelf +6 f %.2g Q %.2g", f, q);
            show<float>("f32", n, low_shelf(f, q, 6));
        }
    for (double f : {1e-4, 1e-5, 5e-6}) {
        std::snprintf(n, 80, "bell +6 f %.2g Q 1", f);
        show<q31>("q31", n, bell(f, 1, 6));
        std::snprintf(n, 80, "low shelf +6 f %.2g Q 1", f);
        show<q31>("q31", n, low_shelf(f, 1, 6));
        std::snprintf(n, 80, "low-pass f %.2g Q 0.71", f);
        show<q31>("q31", n, lowpass(f, 0.7071));
        show<q4_27>("q4.27", n, lowpass(f, 0.7071));
    }
    for (double rate : {48000.0, 96000.0, 192000.0})
        for (double hz : {10.0, 20.0, 40.0}) {
            std::snprintf(n, 80, "matched bell +6 Q 1, %g Hz at %g", hz, rate);
            show<float>("f32", n, matched_bell(hz / rate, 1, 6));
        }
    for (double f : {9e-5, 5e-5, 3e-5})
        for (double q : {0.5, 0.7071, 4.0}) {
            std::snprintf(n, 80, "low-pass f %.1g Q %.2g", f, q);
            show<float>("f32", n, lowpass(f, q));
        }
    for (double e : {1e-3, 1e-4, 1e-5, 1e-6, 3e-7, 1.2e-7}) {
        std::snprintf(n, 80, "one-pole blocker, pole 1 - %.1g", e);
        show<float>("f32", n, {1 - e / 2, -(1 - e / 2), 0, -(1 - e), 0}, 0.5);
        show<q31>("q31", n, {1 - e / 2, -(1 - e / 2), 0, -(1 - e), 0}, 0.5);
        show<q15>("q15", n, {1 - e / 2, -(1 - e / 2), 0, -(1 - e), 0}, 0.5);
        std::snprintf(n, 80, "one-pole smoother, pole 1 - %.1g", e);
        show<float>("f32", n, {e, 0, 0, -(1 - e), 0});
        show<q31>("q31", n, {e, 0, 0, -(1 - e), 0});
    }
    for (double f : {5e-4, 2e-4, 1e-4, 3e-5}) {
        std::snprintf(n, 80, "low-pass f %.1g Q 0.71", f);
        show<q15>("q15", n, lowpass(f, 0.7071));
        std::snprintf(n, 80, "bell +6 Q 1 f %.1g", f);
        show<q15>("q15", n, bell(f, 1, 6));
        std::snprintf(n, 80, "high-pass f %.1g Q 0.71", f);
        show<q15>("q15", n, highpass(f, 0.7071), 0.5);
    }
    today<double>("f64");
    today<float>("f32");
    today<q31>("q31");
    today<q4_27>("q4.27");
    today<q15>("q15");
}
