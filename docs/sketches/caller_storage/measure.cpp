/// @file measure.cpp
/// Throwaway (docs/sketches/caller_storage): what the sketch's delay does, the numbers
/// docs/design/caller_storage.md section 4.6 quotes. Each section is named on the command line,
/// or all run: `response` (a read's gain at a fraction of 0.5, from its weights and measured on
/// the stage), `fade` (a crossfade's middle on noise and on a tone its two times cancel), `nan`
/// (the frames one value that is not a number spoils), `weights` (the weights' form against the
/// Horner form TapTools evaluates, in float).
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
        std::printf("fade, noise: the middle 256 frames %.2f dB against the input\n", 10.0 * std::log10(pmid / pin));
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
        float most = 0;
        for (std::size_t n = 2047; n <= 2048; ++n) most = std::max(most, std::fabs(y[n]));
        float edge = 0;
        for (std::size_t n = 0; n < 16; ++n) edge = std::max(edge, std::fabs(y[n]));
        std::printf("fade, a tone 1000 frames apart: %.2e at its middle frames, %.3f at its start\n", most, edge);
    }

    template <delay_read Read>
    void nan_spread(const char* name) {
        mono<Read> rest(100, Read == delay_read::truncated ? 0.0f : 0.37f, 400, 0);
        mono<Read> fading(100, Read == delay_read::truncated ? 0.0f : 0.37f, 400, 2000);
        std::vector<float> warm(10, 0.25f);
        fading.run(warm);
        fading.set(150, Read == delay_read::truncated ? 0.0f : 0.8f, 400, 2000);
        std::vector<float> a(1000, 0.25f), b(1000, 0.25f);
        a[500] = b[490] = std::numeric_limits<float>::quiet_NaN();
        rest.run(a);
        fading.run(b);
        std::size_t na = 0, nb = 0;
        for (const float v : a) na += std::isnan(v);
        for (const float v : b) nb += std::isnan(v);
        std::printf("nan, %-9s: %zu frames at rest, %zu in a crossfade\n", name, na, nb);
    }

    void weights() {
        // The weights' form against the Horner form, both in float, over 10^6 random fractions
        // and points in [-1, 1).
        float worst = 0;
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
        }
        std::printf("weights: the two forms differ by at most %.3e in float\n", static_cast<double>(worst));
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
    return 0;
}
