// Copyright 2026 Timothy Place
// The forms of candidates.h in float against the same form in double, a high-pass at 20 Hz at 48 kHz in a type of
// four sections, mono: the difference's RMS and peak in dB re full scale, under noise of peak 0.5 and under a 1 kHz
// tone of amplitude 0.5,
//   at rest, orders 1 to 4, over 96,000 frames after 48,000 (plain rows, which every form but `cancelled` runs at
//   rest, and `cancelled` rows);
//   through a change of order over 48,000 frames and the 4,800 after it;
// and `ahead` in double against direct form I in long double by the same schedule of rows, which it is in exact
// arithmetic: the largest difference over the ramp and 4,800 frames after.
//
//   ./build.sh TREE OUT/accuracy20 accuracy20.cpp && OUT/accuracy20 > accuracy20.txt
#include "candidates.h"
#include "cuts_support.h"
using namespace cuts;

constexpr std::size_t at = 48000;
constexpr double f20 = 20.0 / 48000;

template <typename V, form F>
std::vector<V> run(std::array<cd::biquad_row<V>, 4> a, std::array<cd::biquad_row<V>, 4> b, const std::vector<V>& x,
                   std::uint32_t r, bool cancel) {
    if (cancel) {
        a = cancelled(a);
        b = cancelled(b);
    }
    order_ramp<V, 4, 1, F> stage{a, r};
    auto st = std::make_unique<typename order_ramp<V, 4, 1, F>::state>();
    stage.reset(*st);
    std::vector<V> y(x.size());
    for (std::size_t i = 0; i < x.size(); i += 64) {
        if (i == at) {
            stage.set_design(b, r);
        }
        stage.run(*st, x.data() + i, y.data() + i, std::min<std::size_t>(64, x.size() - i));
    }
    return y;
}

struct distance {
    double rms_db, peak_db;
};

static distance apart(const std::vector<float>& a, const std::vector<double>& b, std::size_t from) {
    double sum = 0, peak = 0;
    for (std::size_t i = from; i < a.size(); ++i) {
        const double d = double(a[i]) - b[i];
        sum += d * d;
        peak = std::max(peak, std::fabs(d));
    }
    return {db(std::sqrt(sum / double(a.size() - from))), db(peak)};
}

static std::vector<double> widened(const std::vector<float>& x) {
    return std::vector<double>(x.begin(), x.end());
}

template <form F>
void line(const char* what, unsigned from, unsigned to, std::uint32_t r, bool cancel) {
    const std::size_t n = at + (r == 0 ? 96000 : r + 4800);
    std::printf("%-10s %u to %u over %5u:", what, from, to, r);
    for (int signal = 0; signal < 2; ++signal) {
        const std::vector<float> x = signal ? tone<float>(n, 0.5, 1000.0 / 48000) : noise<float>(n, 0.5, 3);
        const auto af = butterworth_design<float, 8>::from_spec(bq(f20, 1, from));
        const auto bf = butterworth_design<float, 8>::from_spec(bq(f20, 1, to));
        const auto ad = butterworth_design<double, 8>::from_spec(bq(f20, 1, from));
        const auto bd = butterworth_design<double, 8>::from_spec(bq(f20, 1, to));
        const std::vector<float> yf = run<float, F>(af->table(), bf->table(), x, r, cancel);
        const std::vector<double> yd = run<double, F>(ad->table(), bd->table(), widened(x), r, cancel);
        const distance d = apart(yf, yd, at);
        double peak = 0;
        for (std::size_t i = at; i < n; ++i) {
            peak = std::max(peak, std::fabs(yd[i]));
        }
        std::printf("  %s: rms %7.1f dB, peak %7.1f dB (the double output's peak %.3g)", signal ? "tone" : "noise", d.rms_db,
                    d.peak_db, peak);
    }
    std::puts("");
}

/// Direct form I in long double over ahead's schedule: the rows of frame j of the ramp (from 0) are the line's at
/// j - 1, held to its ends, the line over the ramp's frames less two.
static std::vector<long double> reference(const std::array<cd::biquad_row<double>, 4>& a,
                                          const std::array<cd::biquad_row<double>, 4>& b, const std::vector<double>& x,
                                          std::uint32_t r) {
    const long double span = static_cast<long double>((r < 3 ? 3 : r) - 2);
    long double h[5][2] = {};
    std::vector<long double> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        long double t = 0;
        if (i >= at) {
            t = (static_cast<long double>(i - at) - 1) / span;
            t = t < 0 ? 0 : (t > 1 ? 1 : t);
        }
        long double v = x[i];
        for (std::size_t s = 0; s < 4; ++s) {
            long double c[5];
            for (std::size_t j = 0; j < 5; ++j) {
                c[j] = a[s][j] + (static_cast<long double>(b[s][j]) - a[s][j]) * t;
            }
            const long double out = c[0] * v + c[1] * h[s][0] + c[2] * h[s][1] - c[3] * h[s + 1][0] - c[4] * h[s + 1][1];
            h[s][1] = h[s][0];
            h[s][0] = v;
            v = out;
        }
        h[4][1] = h[4][0];
        h[4][0] = v;
        y[i] = v;
    }
    return y;
}

int main() {
    flush_to_zero();
    std::puts("float against double, a high-pass at 20 Hz of 48 kHz, a type of four sections");
    std::puts("\nat rest (a change to the same design, so every form runs its rest)");
    for (unsigned order = 1; order <= 4; ++order) {
        line<form::plain>("plain rows", order, order, 0, false);
    }
    line<form::plain>("cancelled", 1, 1, 0, true);
    line<form::plain>("cancelled", 3, 3, 0, true);
    line<form::direct>("direct", 2, 2, 0, false);
    std::puts("\nthrough a change of order");
    for (const auto& ch : {std::pair<unsigned, unsigned>{1, 2}, {2, 1}, {3, 4}, {2, 4}}) {
        for (const std::uint32_t r : {1024u, 48000u}) {
            line<form::plain>("plain", ch.first, ch.second, r, false);
            line<form::bridge>("bridge", ch.first, ch.second, r, false);
            line<form::direct>("direct", ch.first, ch.second, r, false);
            line<form::ahead>("ahead", ch.first, ch.second, r, false);
            line<form::plain>("cancelled", ch.first, ch.second, r, true);
        }
    }
    std::puts("\n`ahead` in double against direct form I in long double by its schedule: the largest difference over the "
              "ramp and 4,800 frames after it, noise of peak 0.5");
    for (const double hz : {20.0, 100.0, 1000.0}) {
        for (const auto& ch : {std::pair<unsigned, unsigned>{1, 2}, {2, 1}, {3, 4}, {2, 8}, {8, 1}}) {
            std::printf("high-pass %4g Hz, %u to %u:", hz, ch.first, ch.second);
            for (const std::uint32_t r : {0u, 64u, 1024u, 48000u}) {
                const std::size_t n = at + r + 4800;
                const std::vector<double> x = noise<double>(n, 0.5, 5);
                const auto a = butterworth_design<double, 8>::from_spec(bq(hz / 48000, 1, ch.first));
                const auto b = butterworth_design<double, 8>::from_spec(bq(hz / 48000, 1, ch.second));
                const std::vector<double> y = run<double, form::ahead>(a->table(), b->table(), x, r, false);
                const std::vector<long double> ref = reference(a->table(), b->table(), x, r);
                long double worst = 0;
                for (std::size_t i = at; i < n; ++i) {
                    worst = std::max(worst, std::fabs(static_cast<long double>(y[i]) - ref[i]));
                }
                std::printf("  %5u frames %.3g", r, static_cast<double>(worst));
            }
            std::puts("");
        }
    }
}
