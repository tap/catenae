// Copyright 2026 Timothy Place
// The distance of each format's stage from the double stage of the same spec: a cut of order N in its own type
// (butterworth_design<S, N> and biquad<S, 1, (N + 1) / 2>; svf_design<S, (N + 1) / 2> with the spec's order N),
// mono, at 48 kHz, corners of 20 Hz, 100 Hz, 1 kHz and 5 kHz, orders 1 to 8, both responses. Two signals: noise
// of peak 0.5, and a 1 kHz tone of amplitude 0.5. 144,000 frames; the RMS of the difference over the last
// 96,000, in dB below full scale (a fixed format's full scale is 1.0), and the double stage's own RMS there.
// A fixed format's distance holds its design's rounding too: the designer makes it in that format. A cell
// marked * is one where the double stage's output passes full scale (noise through a steep high-pass rings past
// 1.0), which q15 and q31 hold at their rail: the distance there is the rail's, in both families alike.
//
//   ./build.sh TREE OUT/distance distance.cpp && OUT/distance > distance.txt
#include "cuts_support.h"
using namespace cuts;

constexpr double rate = 48000.0;
constexpr std::array<double, 4> corners = {20, 100, 1000, 5000};
constexpr std::size_t frames = 144000, from = 48000;

template <typename V>
double rms_of(const std::vector<V>& y, const std::vector<double>* reference, double one) {
    double sum = 0;
    for (std::size_t i = from; i < y.size(); ++i) {
        const double d = double(y[i]) / one - (reference ? (*reference)[i] : 0.0);
        sum += d * d;
    }
    return std::sqrt(sum / double(y.size() - from));
}

/// One cell: the format's output against double's, or "refused".
template <typename S, std::size_t N, int Family>
void cell(double hz, int hp, int signal) {
    constexpr std::size_t K = (N + 1) / 2;
    using V = storage_t<S>;
    const double f = hz / rate;
    const std::vector<V> x = signal ? tone<S>(frames, 0.5, 1000.0 / rate) : noise<S>(frames, 0.5, 11);
    const std::vector<double> xd = signal ? tone<double>(frames, 0.5, 1000.0 / rate) : noise<double>(frames, 0.5, 11);
    std::vector<V> y;
    std::vector<double> yd;
    if (Family == 0) {
        const auto d = butterworth_design<S, N>::from_spec(bq(f, hp, 0));
        const auto r = butterworth_design<double, N>::from_spec(bq(f, hp, 0));
        if (!d || !r) {
            std::printf("  refused ");
            return;
        }
        y = through<biquad<S, 1, K>, biquad_design<S, K>, V>(*d, x);
        yd = through<biquad<double, 1, K>, biquad_design<double, K>, double>(*r, xd);
    }
    else {
        const auto d = svf_design<S, K>::from_spec(sv<S>(f, hp, N));
        const auto r = svf_design<double, K>::from_spec(sv<double>(f, hp, N));
        if (!d || !r) {
            std::printf("  refused ");
            return;
        }
        y = through<svf<S, 1, K>, svf_design<S, K>, V>(*d, x);
        yd = through<svf<double, 1, K>, svf_design<double, K>, double>(*r, xd);
    }
    double peak = 0;
    for (const double v : yd) {
        peak = std::max(peak, std::fabs(v));
    }
    // The largest value the storage holds, in full scales: 1 for q15 and q31, 16 for Q4.27.
    const bool rail = format_traits<S>::is_fixed_point && peak >= std::ldexp(1.0, format_traits<S>::integer_bits);
    std::printf(" %8.1f%c", db(rms_of(y, &yd, one_of<S>())), rail ? '*' : ' ');
}

template <typename S, int Family>
void row(const char* name, double hz, int hp, int signal) {
    std::printf("%-6s %-6s %-9s %5g Hz %-5s", name, Family ? "svf" : "biquad", hp ? "high-pass" : "low-pass", hz,
                signal ? "tone" : "noise");
    cell<S, 1, Family>(hz, hp, signal);
    cell<S, 2, Family>(hz, hp, signal);
    cell<S, 3, Family>(hz, hp, signal);
    cell<S, 4, Family>(hz, hp, signal);
    cell<S, 5, Family>(hz, hp, signal);
    cell<S, 6, Family>(hz, hp, signal);
    cell<S, 7, Family>(hz, hp, signal);
    cell<S, 8, Family>(hz, hp, signal);
    std::puts("");
}

template <typename S>
void format(const char* name) {
    for (int signal = 0; signal < 2; ++signal) {
        for (int hp = 1; hp >= 0; --hp) {
            for (const double hz : corners) {
                row<S, 0>(name, hz, hp, signal);
                row<S, 1>(name, hz, hp, signal);
            }
        }
    }
    std::puts("");
}

int main() {
    flush_to_zero();
    std::puts("RMS of (the format's output - the double stage's), dB below full scale; columns: orders 1 to 8");
    format<float>("float");
    format<q31>("q31");
    format<q4_27>("q4_27");
    format<q15>("q15");
    std::puts("the double stage's own output, RMS in dB below full scale, for scale; columns: orders 1 to 8");
    for (int signal = 0; signal < 2; ++signal) {
        for (int hp = 1; hp >= 0; --hp) {
            for (const double hz : corners) {
                std::printf("double biquad %-9s %5g Hz %-5s", hp ? "high-pass" : "low-pass", hz, signal ? "tone" : "noise");
                const std::vector<double> x = signal ? tone<double>(frames, 0.5, 1000.0 / rate) : noise<double>(frames, 0.5, 11);
                for (unsigned n = 1; n <= 8; ++n) {
                    const auto r = butterworth_design<double, 8>::from_spec(bq(hz / rate, hp, n));
                    const auto y = through<biquad<double, 1, 4>, biquad_design<double, 4>, double>(*r, x);
                    std::printf(" %8.1f", db(rms_of(y, nullptr, 1.0)));
                }
                std::puts("");
            }
        }
    }
}
