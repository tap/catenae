// Copyright 2026 Timothy Place
//
// ends.cpp: where each family's cut is the Butterworth asked for, at the ends of the range, over the tree with
// cuts.patch (built by ../cuts/build.sh TREE OUT ends.cpp). Each stage, an order in its own type, is run on a tone
// of 0.5 under flush-to-zero until it settles, and its gain there is printed beside the bilinear Butterworth
// formula's, in dB: a low cut and a high cut at 0.0001 and at 0.4999, at the corner and a third of a decade into
// the stopband; then what a high cut at 0.0001 and at 20 Hz of 48 kHz leaves of a tone a decade under its corner,
// as the tone's part of the output and as the output's largest value.
#include "cuts_support.h"
using namespace cuts;

static bool k_whole = false; // the output's largest value in the window, where set, and not the tone's part alone

// The settled amplitude of a tone at f through the stage, over the last `cycles` cycles, as a gain in dB.
template <typename T, typename D, typename S>
double settled(const D& d, double f, std::size_t frames, std::size_t window) {
    using V      = storage_t<S>;
    const auto x = tone<S>(frames, 0.5, f);
    const auto y = through<T, D, V>(d, x);
    double     c = 0, s = 0;
    for (std::size_t i = frames - window; i < frames; ++i) {
        const double v = double(y[i]) / one_of<S>();
        c += v * std::cos(2 * pi * f * double(i)), s += v * std::sin(2 * pi * f * double(i));
    }
    if (k_whole) {
        double p = 0;
        for (std::size_t i = frames - window; i < frames; ++i) p = std::fmax(p, std::fabs(double(y[i]) / one_of<S>()));
        return db(p / 0.5);
    }
    return db(2 * std::hypot(c, s) / double(window) / 0.5);
}
double formula(double f, double fc, int hp, unsigned n) {
    const double r = std::tan(pi * f) / std::tan(pi * fc);
    return -10 * std::log10(1 + std::pow(hp ? 1 / r : r, 2.0 * n));
}
template <typename S, unsigned N>
double biquad_at(double fc, int hp, double f, std::size_t frames, std::size_t window) {
    const auto d = butterworth_design<S, N>::from_spec(bq(fc, hp, 0));
    constexpr std::size_t K = (N + 1) / 2;
    return d ? settled<biquad<S, 1, K>, biquad_design<S, K>, S>(*d, f, frames, window) : 999.0;
}
template <typename S, unsigned N>
double svf_at(double fc, int hp, double f, std::size_t frames, std::size_t window) {
    constexpr std::size_t K = (N + 1) / 2;
    const auto            d = svf_design<S, K>::from_spec(sv<S>(fc, hp, N));
    return d ? settled<svf<S, 1, K>, svf_design<S, K>, S>(*d, f, frames, window) : 999.0;
}
template <typename S>
void edge(const char* name, double fc, int hp, double f, std::size_t frames, std::size_t window) {
    char what[96];
    std::snprintf(what, sizeof what, "%s biquad %s at %g, tone at %g", name, hp ? "high-pass" : "low-pass", fc, f);
    std::printf("%-52s N 1 %8.2f (%8.2f)  N 2 %8.2f (%8.2f)  N 5 %8.2f (%8.2f)  N 8 %8.2f (%8.2f)  N 16 %8.2f (%8.2f)\n", what,
                biquad_at<S, 1>(fc, hp, f, frames, window), formula(f, fc, hp, 1), biquad_at<S, 2>(fc, hp, f, frames, window), formula(f, fc, hp, 2),
                biquad_at<S, 5>(fc, hp, f, frames, window), formula(f, fc, hp, 5), biquad_at<S, 8>(fc, hp, f, frames, window), formula(f, fc, hp, 8),
                biquad_at<S, 16>(fc, hp, f, frames, window), formula(f, fc, hp, 16));
    std::snprintf(what, sizeof what, "%s svf    %s at %g, tone at %g", name, hp ? "high-pass" : "low-pass", fc, f);
    std::printf("%-52s N 1 %8.2f (%8.2f)  N 2 %8.2f (%8.2f)  N 5 %8.2f (%8.2f)  N 8 %8.2f (%8.2f)\n", what, svf_at<S, 1>(fc, hp, f, frames, window),
                formula(f, fc, hp, 1), svf_at<S, 2>(fc, hp, f, frames, window), formula(f, fc, hp, 2), svf_at<S, 5>(fc, hp, f, frames, window),
                formula(f, fc, hp, 5), svf_at<S, 8>(fc, hp, f, frames, window), formula(f, fc, hp, 8));
}
template <typename S>
void leak(const char* name, double fc) {
    const double      f = fc / 10;
    const std::size_t period = std::size_t(std::lround(1 / f)), frames = 30 * period, window = 10 * period;
    char              what[96];
    std::snprintf(what, sizeof what, "%s biquad high-pass at %g, tone at %g", name, fc, f);
    std::printf("%-52s N 1 %8.1f  N 2 %8.1f  N 3 %8.1f  N 4 %8.1f  N 6 %8.1f  N 8 %8.1f\n", what, biquad_at<S, 1>(fc, 1, f, frames, window),
                biquad_at<S, 2>(fc, 1, f, frames, window), biquad_at<S, 3>(fc, 1, f, frames, window), biquad_at<S, 4>(fc, 1, f, frames, window),
                biquad_at<S, 6>(fc, 1, f, frames, window), biquad_at<S, 8>(fc, 1, f, frames, window));
    std::snprintf(what, sizeof what, "%s svf    high-pass at %g, tone at %g", name, fc, f);
    std::printf("%-52s N 1 %8.1f  N 2 %8.1f  N 3 %8.1f  N 4 %8.1f  N 6 %8.1f  N 8 %8.1f\n", what, svf_at<S, 1>(fc, 1, f, frames, window),
                svf_at<S, 2>(fc, 1, f, frames, window), svf_at<S, 3>(fc, 1, f, frames, window), svf_at<S, 4>(fc, 1, f, frames, window),
                svf_at<S, 6>(fc, 1, f, frames, window), svf_at<S, 8>(fc, 1, f, frames, window));
}
int main() {
    flush_to_zero();
    std::printf("the stage's settled gain on a tone of 0.5, dB, and in parentheses the Butterworth formula's\n");
    edge<float>("float ", 1e-4, 0, 1e-4, 1000000, 200000);
    edge<float>("float ", 1e-4, 0, 3e-4, 1000000, 200000);
    edge<float>("float ", 1e-4, 1, 1e-4, 1000000, 200000);
    edge<float>("float ", 0.4999, 1, 0.4999, 1000000, 200000);
    edge<float>("float ", 0.4999, 0, 0.4999, 1000000, 200000);
    edge<double>("double", 1e-4, 0, 1e-4, 1000000, 200000);
    edge<double>("double", 1e-4, 0, 3e-4, 1000000, 200000);
    edge<q31>("q31   ", 1e-4, 0, 1e-4, 1000000, 200000);
    edge<q31>("q31   ", 1e-4, 0, 3e-4, 1000000, 200000);
    std::printf("what a high cut leaves of a tone of 0.5 a decade under its corner, dB re the input: the tone's part of the output\n");
    leak<float>("float ", 1e-4);
    leak<double>("double", 1e-4);
    leak<float>("float ", 20.0 / 48000);
    leak<double>("double", 20.0 / 48000);
    std::printf("the same, the output's largest value\n");
    k_whole = true;
    leak<float>("float ", 1e-4);
    leak<double>("double", 1e-4);
    leak<float>("float ", 20.0 / 48000);
    leak<double>("double", 20.0 / 48000);
}
