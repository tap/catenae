/// @file measure.cpp
/// Throwaway (docs/sketches/caller_storage): what the sketch's delay does, the numbers
/// docs/design/caller_storage.md section 4.6 quotes. Each section is named on the command line,
/// or all run: `response` (a read's gain at a fraction of 0.5, from its weights and measured on
/// the stage), `fade` (a crossfade's middle on noise and on a tone its two times cancel), `nan`
/// (the frames one value that is not a number spoils, at rest and in two and three reads),
/// `weights` (the weights' form against the Horner form TapTools evaluates, in float),
/// `deviation` (the designer's deviation against a read's group delay on a fine grid), `overshoot`
/// (the largest sum of a read's weights' magnitudes).
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <limits>
#include <vector>

#include "delay_line_sketch.h"

namespace {

    using sketch::delay_read;

    std::uint32_t g_seed = 11u;

    float noise() {
        g_seed = g_seed * 1664525u + 1013904223u;
        return static_cast<float>(static_cast<double>(g_seed >> 8) / 8388608.0 - 1.0);
    }

    template <delay_read Read>
    struct mono {
        using stage_t = sketch::delay_line<float, 1, Read>;
        stage_t                     stage;
        std::vector<float>          backing;
        typename stage_t::state     st{};
        catenae::no_workspace       ws{};

        mono(std::uint32_t frames, float f, std::uint32_t longest, std::uint32_t fade)
        : stage(stage_t::design_type::from_spec({frames, f, longest, fade}).value()), backing(stage.backing_size()) {
            stage.reset(st, catenae::span<float>(backing.data(), backing.size()));
        }

        void set(std::uint32_t frames, float f, std::uint32_t longest, std::uint32_t fade) {
            stage.set_design(stage_t::design_type::from_spec({frames, f, longest, fade}).value());
        }

        void run(std::vector<float>& x) {
            stage.run(st, ws, catenae::span<const float>(x.data(), x.size()), catenae::span<float>(x.data(), x.size()));
        }
    };

    template <delay_read Read>
    void response(const char* name) {
        const auto w = sketch::weights_of<long double, Read>(10, 0.5L).w;
        const int  lags[4] = {2, 1, 0, -1}; // oldest first, relative to d (Hermite's); linear's are 1, 0
        std::printf("%s at a fraction of 0.5:\n", name);
        for (const double nyq : {0.1, 0.25, 0.5, 0.75, 0.9}) {
            const long double om = 3.14159265358979323846L * nyq;
            std::complex<long double> h = 0;
            for (std::size_t j = 0; j < w.size(); ++j) {
                const int lag = w.size() == 4 ? lags[j] : static_cast<int>(1 - j);
                h += w[j] * std::polar(1.0L, -om * lag);
            }
            mono<Read> m(10, 0.5f, 64, 0);
            std::vector<float> x(8192);
            for (std::size_t n = 0; n < x.size(); ++n) x[n] = static_cast<float>(std::sin(static_cast<double>(om) * n));
            std::vector<float> in = x;
            m.run(x);
            double pi = 0, po = 0;
            for (std::size_t n = 1024; n < x.size(); ++n) { pi += double(in[n]) * in[n]; po += double(x[n]) * x[n]; }
            std::printf("  %.2f of Nyquist: %8.3f dB from its weights, %8.3f dB measured\n", nyq,
                        static_cast<double>(20.0L * std::log10(std::abs(h))), 10.0 * std::log10(po / pi));
        }
    }

    void fade() {
        // Noise: a fade of 4096 frames from 100 to 1100 frames, the middle 256 frames' power
        // against the input's, over 64 runs.
        double pin = 0, pmid = 0;
        for (int run = 0; run < 64; ++run) {
            mono<delay_read::hermite> m(100, 0.0f, 2000, 4096);
            std::vector<float> x(3000);
            for (auto& v : x) v = noise();
            m.run(x);
            m.set(1100, 0.0f, 2000, 4096);
            std::vector<float> y(4096);
            for (auto& v : y) v = noise();
            std::vector<float> in = y;
            m.run(y);
            for (std::size_t n = 2048 - 128; n < 2048 + 128; ++n) { pin += double(in[n]) * in[n]; pmid += double(y[n]) * y[n]; }
        }
        // What the linear law gives two uncorrelated reads over those frames: the mean of
        // (1 - g)^2 + g^2, g = k / 4096.
        double expect = 0;
        for (std::size_t n = 2048 - 128; n < 2048 + 128; ++n) {
            const double g = static_cast<double>(n + 1) / 4096.0;
            expect += (1 - g) * (1 - g) + g * g;
        }
        std::printf("fade, noise: the middle 256 frames %.2f dB against the input; the law's expectation %.3f dB\n",
                    10.0 * std::log10(pmid / pin), 10.0 * std::log10(expect / 256.0));
        // A tone whose period is 2000 frames: 1000 frames apart its two reads are in opposite
        // phase, and the middle of the fade cancels.
        mono<delay_read::hermite> m(100, 0.0f, 2000, 4096);
        const double om = 2.0 * 3.14159265358979323846 / 2000.0;
        std::size_t n0 = 0;
        std::vector<float> x(3000);
        for (auto& v : x) v = static_cast<float>(std::sin(om * double(n0++)));
        m.run(x);
        m.set(1100, 0.0f, 2000, 4096);
        std::vector<float> y(4096);
        for (auto& v : y) v = static_cast<float>(std::sin(om * double(n0++)));
        m.run(y);
        // Two reads in opposite phase leave |1 - 2g| of the tone: the largest over the middle 128
        // frames against the law's largest there.
        float  most = 0;
        double law  = 0;
        for (std::size_t n = 2048 - 64; n < 2048 + 64; ++n) {
            most = std::max(most, std::fabs(y[n]));
            law  = std::max(law, std::fabs(1.0 - 2.0 * static_cast<double>(n + 1) / 4096.0));
        }
        float edge = 0;
        for (std::size_t n = 0; n < 16; ++n) edge = std::max(edge, std::fabs(y[n]));
        std::printf("fade, a tone 1000 frames apart: at most %.3e over the middle 128 frames, the law |1 - 2g| %.3e; %.3f at its start\n",
                    static_cast<double>(most), law, static_cast<double>(edge));
    }

    template <delay_read Read>
    void nan_spread(const char* name) {
        mono<Read> rest(100, Read == delay_read::truncated ? 0.0f : 0.37f, 400, 0);
        mono<Read> fading(100, Read == delay_read::truncated ? 0.0f : 0.37f, 400, 2000);
        std::vector<float> warm(10, 0.25f);
        fading.run(warm);
        fading.set(150, Read == delay_read::truncated ? 0.0f : 0.8f, 400, 2000);
        mono<Read> three(100, Read == delay_read::truncated ? 0.0f : 0.37f, 400, 2000);
        three.run(warm);
        three.set(150, Read == delay_read::truncated ? 0.0f : 0.8f, 400, 2000);
        std::vector<float> more(10, 0.25f);
        three.run(more);
        three.set(250, Read == delay_read::truncated ? 0.0f : 0.6f, 400, 2000);
        std::vector<float> a(1000, 0.25f), b(1000, 0.25f), c(1000, 0.25f);
        a[500] = b[490] = c[480] = std::numeric_limits<float>::quiet_NaN();
        rest.run(a);
        fading.run(b);
        three.run(c);
        std::size_t na = 0, nb = 0, nc = 0;
        for (const float v : a) na += std::isnan(v);
        for (const float v : b) nb += std::isnan(v);
        for (const float v : c) nc += std::isnan(v);
        std::printf("nan, %-9s: %zu frames at rest, %zu in two reads, %zu in three\n", name, na, nb, nc);
    }

    void weights() {
        // The weights' form against the Horner form, both in float, over 10^6 random fractions
        // and points in [-1, 1), from a seed of its own so the figures do not depend on the
        // sections run before it.
        g_seed       = 11u;
        float  worst = 0;
        double err_w = 0, err_h = 0, sq_w = 0, sq_h = 0;
        for (int i = 0; i < 1000000; ++i) {
            const float f = (noise() + 1.0f) * 0.5f * 0.999f;
            const float pm1 = noise(), p0 = noise(), p1 = noise(), p2 = noise();
            const auto  w = sketch::weights_of<float, delay_read::hermite>(1, f).w;
            const float a = w[0] * p2 + w[1] * p1 + w[2] * p0 + w[3] * pm1;
            const float c1 = 0.5f * (p1 - pm1);
            const float c2 = pm1 - 2.5f * p0 + 2.0f * p1 - 0.5f * p2;
            const float c3 = 0.5f * (p2 - pm1) + 1.5f * (p0 - p1);
            const float b = ((c3 * f + c2) * f + c1) * f + p0;
            worst = std::max(worst, std::fabs(a - b));
            // Each against the read in long double from the same float points and fraction.
            const auto        x = sketch::weights_of<long double, delay_read::hermite>(1, static_cast<long double>(f)).w;
            const long double e = x[0] * p2 + x[1] * p1 + x[2] * p0 + x[3] * pm1;
            const double      da = static_cast<double>(std::fabs(static_cast<long double>(a) - e));
            const double      db = static_cast<double>(std::fabs(static_cast<long double>(b) - e));
            err_w = std::max(err_w, da);
            err_h = std::max(err_h, db);
            sq_w += da * da;
            sq_h += db * db;
        }
        std::printf("weights: the two forms differ by at most %.3e in float\n", static_cast<double>(worst));
        std::printf("weights: against the read in long double, the weights' form at most %.3e (rms %.2e), "
                    "the Horner form at most %.3e (rms %.2e)\n",
                    err_w, std::sqrt(sq_w / 1e6), err_h, std::sqrt(sq_h / 1e6));
    }

    /// The group delay of a read at d + f on a grid of 4096 points to `band` of Nyquist, in long
    /// double, its largest departure from d + f; beside the designer's in float.
    template <delay_read Read>
    void deviation(const char* name) {
        for (const float f : {0.1f, 0.25f, 0.37f, 0.5f, 0.75f, 0.9f}) {
            const auto        w    = sketch::weights_of<long double, Read>(10, static_cast<long double>(f)).w;
            const std::size_t p    = w.size();
            const long double base = Read == delay_read::hermite ? -1.0L : 0.0L; // relative to d
            long double       most[2] = {0, 0};
            const double      bands[2] = {0.5, 0.9};
            for (int b = 0; b < 2; ++b) {
                for (int i = 0; i <= 4096; ++i) {
                    const long double om = 3.14159265358979323846L * bands[b] * i / 4096.0L;
                    std::complex<long double> num = 0, den = 0;
                    for (std::size_t j = 0; j < p; ++j) {
                        const long double m = static_cast<long double>(p - 1 - j);
                        num += m * w[j] * std::polar(1.0L, -om * m);
                        den += w[j] * std::polar(1.0L, -om * m);
                    }
                    const long double dep = std::fabs(base + std::real(num / den) - static_cast<long double>(f));
                    most[b]               = std::max(most[b], dep);
                }
            }
            const auto d = sketch::delay_line_design<float, Read>::from_spec({10, f, 64, 0}).value();
            std::printf("deviation, %-7s at %.2f: the designer's %.4f; on a fine grid %.4f to half of Nyquist, %.4f to 0.9\n",
                        name, static_cast<double>(f), static_cast<double>(d.deviation()), static_cast<double>(most[0]),
                        static_cast<double>(most[1]));
        }
    }

    void overshoot() {
        long double most = 0, at = 0;
        for (int i = 0; i < 1000; ++i) {
            const long double f = i / 1000.0L;
            const auto        w = sketch::weights_of<long double, delay_read::hermite>(1, f).w;
            const long double s = std::fabs(w[0]) + std::fabs(w[1]) + std::fabs(w[2]) + std::fabs(w[3]);
            if (s > most) { most = s; at = f; }
        }
        std::printf("overshoot: Hermite's weights' magnitudes sum to at most %.4Lf, at a fraction of %.3Lf\n", most, at);
    }

    bool wants(int argc, char** argv, const char* name) {
        if (argc < 2) return true;
        for (int i = 1; i < argc; ++i) if (std::strcmp(argv[i], name) == 0) return true;
        return false;
    }

} // namespace

int main(int argc, char** argv) {
    if (wants(argc, argv, "response")) {
        response<delay_read::linear>("linear");
        response<delay_read::hermite>("Hermite");
    }
    if (wants(argc, argv, "fade")) fade();
    if (wants(argc, argv, "nan")) {
        nan_spread<delay_read::truncated>("truncated");
        nan_spread<delay_read::linear>("linear");
        nan_spread<delay_read::hermite>("Hermite");
    }
    if (wants(argc, argv, "weights")) weights();
    if (wants(argc, argv, "deviation")) {
        deviation<delay_read::linear>("linear");
        deviation<delay_read::hermite>("Hermite");
    }
    if (wants(argc, argv, "overshoot")) overshoot();
    return 0;
}
