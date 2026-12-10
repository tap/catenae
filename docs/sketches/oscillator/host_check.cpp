/// @file host_check.cpp
/// Holds the C++ skeleton (oscillator_sketch.h) to the model (model.py): the two-point kernel in
/// double bit for bit, the sine and the four-point kernel within a stated difference, the float
/// kernels within theirs; then what the model does not run: a phasor's sync against the free
/// oscillator, controls out of range, and the largest sample before the clamp. Throwaway.
//
// Copyright 2026 Timothy Place
//
//   python3 docs/sketches/oscillator/model.py vectors vectors.txt
//   build-oscillator/host_check vectors.txt
//
// Built with contraction off, as the battery is (CMakeLists.txt).

#define SKETCH_RECORD_PEAK 1

#include <cinttypes>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "oscillator_sketch.h"

namespace {

using sketch::control;
using sketch::shape;

struct vector_case {
    std::string               name;
    int                       kernel = 2;
    shape                     form   = shape::saw;
    double                    width  = 0.5;
    int                       bits   = 0;
    std::size_t               first  = 0;
    double                    tolerance = 0.0, tolerance_float = 0.0;
    std::vector<std::int32_t> increment, source;
    std::vector<double>       expected;
};

constexpr std::size_t k_block = 61; // frames a call: not a divisor of anything, so the state is carried

int g_failures = 0;

void fail(const std::string& what) {
    std::printf("  FAILED: %s\n", what.c_str());
    ++g_failures;
}

template <typename S>
sketch::oscillator_design<S> design_of(const vector_case& c) {
    sketch::oscillator_design<S> d;
    d.form      = c.form;
    d.frequency = static_cast<double>(c.increment[0]) / 4294967296.0;
    d.width     = c.width;
    return d;
}

template <typename S>
void controls_of(const vector_case& c, std::vector<S>& frequency, std::vector<S>& sync) {
    for (std::size_t i = 0; i < c.increment.size(); ++i) {
        frequency.push_back(static_cast<S>(static_cast<double>(c.increment[i]) / 2147483648.0));
        sync.push_back(static_cast<S>(static_cast<double>(c.source[i]) / 2147483648.0));
    }
}

/// One case through one type of generator, a block at a time. Bits: which controls the type takes.
template <typename Generator, typename S, int Bits>
std::vector<S> run(const Generator& g, const vector_case& c) {
    std::vector<S> frequency, sync, out(c.increment.size());
    controls_of(c, frequency, sync);
    typename Generator::state st{};
    g.reset(st);
    for (std::size_t at = 0; at < out.size(); at += k_block) {
        const std::size_t            count = out.size() - at < k_block ? out.size() - at : k_block;
        const catenae::span<S>       o(out.data() + at, count);
        const catenae::span<const S> f(frequency.data() + at, count), m(sync.data() + at, count);
        if constexpr (Bits == 0) {
            g.generate(st, o);
        }
        else if constexpr (Bits == 3) {
            g.generate(st, o, f, m);
        }
        else {
            g.generate(st, o, Bits == 1 ? f : m);
        }
    }
    return out;
}

template <typename S>
std::vector<S> run_case(const vector_case& c) {
    const sketch::oscillator_design<S> d = design_of<S>(c);
    if (c.kernel == 4) {
        if (c.bits == 0) {
            return run<sketch::oscillator4<S, 1, control::none>, S, 0>(sketch::oscillator4<S, 1, control::none>(d), c);
        }
        return run<sketch::oscillator4<S, 1, control::frequency>, S, 1>(sketch::oscillator4<S, 1, control::frequency>(d), c);
    }
    switch (c.bits) {
    case 0:
        return run<sketch::oscillator<S, 1, control::none>, S, 0>(sketch::oscillator<S, 1, control::none>(d), c);
    case 1:
        return run<sketch::oscillator<S, 1, control::frequency>, S, 1>(sketch::oscillator<S, 1, control::frequency>(d), c);
    case 2:
        return run<sketch::oscillator<S, 1, control::sync>, S, 2>(sketch::oscillator<S, 1, control::sync>(d), c);
    default:
        return run<sketch::oscillator<S, 1, control::frequency | control::sync>, S, 3>(
            sketch::oscillator<S, 1, control::frequency | control::sync>(d), c);
    }
}

std::vector<vector_case> read(const char* path) {
    std::vector<vector_case> cases;
    std::ifstream            in(path);
    std::string              line;
    while (std::getline(in, line)) {
        if (line.rfind("case ", 0) == 0) {
            std::istringstream words(line);
            std::string        word, form;
            std::size_t        frames = 0;
            vector_case        c;
            words >> word >> c.name >> c.kernel >> form >> c.width >> c.bits >> frames >> c.first >> c.tolerance >> c.tolerance_float;
            c.form = form == "saw" ? shape::saw : form == "pulse" ? shape::pulse : form == "triangle" ? shape::triangle : shape::sine;
            c.increment.reserve(frames);
            cases.push_back(c);
            continue;
        }
        long long          inc = 0, m = 0;
        unsigned long long bits = 0;
        if (cases.empty() || std::sscanf(line.c_str(), "%lld %lld %llx", &inc, &m, &bits) != 3) {
            std::printf("vectors: a line that is no case and no frame: %s\n", line.c_str());
            std::exit(2);
        }
        double        value = 0.0;
        std::uint64_t word  = bits;
        std::memcpy(&value, &word, sizeof value);
        cases.back().increment.push_back(static_cast<std::int32_t>(inc));
        cases.back().source.push_back(static_cast<std::int32_t>(m));
        cases.back().expected.push_back(value);
    }
    return cases;
}

void against_the_model(const std::vector<vector_case>& cases) {
    std::printf("the skeleton against the model, %zu frames a call\n", k_block);
    std::printf("  %-22s %8s  %-34s %s\n", "case", "frames", "double", "float: the largest difference");
    for (const vector_case& c : cases) {
        const std::vector<double> d = run_case<double>(c);
        const std::vector<float>  f = run_case<float>(c);
        std::size_t               differ = 0;
        double                    worst = 0.0, worst_float = 0.0;
        for (std::size_t i = c.first; i < d.size(); ++i) {
            differ += d[i] == c.expected[i] ? 0u : 1u;
            worst       = std::fmax(worst, std::fabs(d[i] - c.expected[i]));
            worst_float = std::fmax(worst_float, std::fabs(static_cast<double>(f[i]) - c.expected[i]));
        }
        char text[64];
        if (c.tolerance == 0.0) {
            std::snprintf(text, sizeof text, differ == 0 ? "bit for bit" : "%zu frames differ, by %.2e", differ, worst);
        }
        else {
            std::snprintf(text, sizeof text, "within %.2e (limit %.0e)", worst, c.tolerance);
        }
        std::printf("  %-22s %8zu  %-34s %.2e\n", c.name.c_str(), d.size() - c.first, text, worst_float);
        if (c.tolerance == 0.0 ? differ != 0 : !(worst <= c.tolerance)) {
            fail(c.name + " in double");
        }
        if (!(worst_float <= c.tolerance_float)) {
            fail(c.name + " in float");
        }
    }
}

/// A phasor's phase as a sync source: the synced oscillator against the free one of the phasor's design.
template <typename S>
void phasor_sync(const char* name) {
    double worst = 0.0;
    for (const double frequency : {0.009033203125, 0.0146728515625, 0.1, 0.37}) {
        for (const shape form : {shape::saw, shape::pulse, shape::triangle, shape::sine}) {
            sketch::oscillator_design<S> d;
            d.form      = form;
            d.frequency = frequency;
            d.width     = 0.3;
            const sketch::oscillator<S, 1, control::none> free(d);
            const sketch::oscillator<S, 1, control::sync> synced(d);
            const sketch::phasor<S>                       source(frequency);
            typename sketch::oscillator<S, 1, control::none>::state a{};
            typename sketch::oscillator<S, 1, control::sync>::state b{};
            typename sketch::phasor<S>::state                       p{};
            free.reset(a);
            synced.reset(b);
            source.reset(p);
            std::vector<S> x(4096), y(4096), m(4096);
            source.generate(p, catenae::span<S>(m));
            free.generate(a, catenae::span<S>(x));
            synced.generate(b, catenae::span<S>(y), catenae::span<const S>(m));
            for (std::size_t i = 0; i < x.size(); ++i) {
                worst = std::fmax(worst, std::fabs(static_cast<double>(x[i]) - static_cast<double>(y[i])));
            }
        }
    }
    std::printf("  %-7s synced to a phasor of its own design, against itself free: the largest difference %.2e\n", name, worst);
    if (!(worst <= (sizeof(S) == 4 ? 2e-5 : 1e-8))) {
        fail(std::string("phasor sync in ") + name);
    }
}

/// Controls out of range and not numbers.
template <typename S>
void wild(const char* name) {
    const S nan = std::numeric_limits<S>::quiet_NaN(), inf = std::numeric_limits<S>::infinity();
    bool    ok  = sketch::detail::increment_of(nan) == 0 && sketch::detail::increment_of(inf) == 0x7FFFFFFF &&
                  sketch::detail::increment_of(-inf) == -0x7FFFFFFF - 1 && sketch::detail::increment_of(S(1)) == 0x7FFFFFFF &&
                  sketch::detail::increment_of(S(-1)) == -0x7FFFFFFF - 1 && sketch::detail::increment_of(S(3)) == 0x7FFFFFFF &&
                  sketch::detail::increment_of(S(0.5)) == 0x40000000 && sketch::detail::increment_of(S(-0.5)) == -0x40000000;
    ok = ok && sketch::detail::phase_of(nan) == -0x7FFFFFFF - 1 && sketch::detail::phase_of(inf) == -0x7FFFFFFF - 1 &&
         sketch::detail::phase_of(S(1)) == -0x7FFFFFFF - 1 && sketch::detail::phase_of(S(-1)) == -0x7FFFFFFF - 1 &&
         sketch::detail::phase_of(S(1.5)) == -0x40000000 && sketch::detail::phase_of(S(-1.5)) == 0x40000000 &&
         sketch::detail::phase_of(S(2.25)) == 0x20000000 && sketch::detail::phase_of(S(0.5)) == 0x40000000;
    // a frequency that is not a number holds the phase: the output is one value
    sketch::oscillator_design<S> d;
    d.frequency = 0.01;
    const sketch::oscillator<S, 1, control::frequency>                g(d);
    typename sketch::oscillator<S, 1, control::frequency>::state st{};
    g.reset(st);
    std::vector<S> c(64, nan), out(64);
    g.generate(st, catenae::span<S>(out), catenae::span<const S>(c));
    for (std::size_t i = 2; i < out.size(); ++i) {
        ok = ok && out[i] == out[1];
    }
    // held: the last increment carries on
    c.assign(64, S(0.25));
    g.generate(st, catenae::span<S>(out), catenae::span<const S>(c));
    const std::uint32_t before = st.phase;
    g.generate_held(st, catenae::span<S>(out));
    ok = ok && st.phase - before == 64u * 0x20000000u;
    std::printf("  %-7s controls out of range and not numbers, and the held form: %s\n", name, ok ? "as the design has them" : "NOT");
    if (!ok) {
        fail(std::string("wild controls in ") + name);
    }
}

std::uint32_t g_random = 0x12345678u;

double uniform() { // xorshift32, on [0, 1)
    g_random ^= g_random << 13;
    g_random ^= g_random >> 17;
    g_random ^= g_random << 5;
    return static_cast<double>(g_random) / 4294967296.0;
}

/// The largest sample before the clamp, over the amplitude, less 1: the straight shapes, and the sine.
template <typename S>
void peaks(const char* name) {
    constexpr std::size_t frames = 2048;
    std::vector<S>        out(frames), f(frames), m(frames);
    g_random = 0x12345678u; // each format sees the same designs
    const auto sweep = [&](bool sine, int bits, bool noise, double span) {
        sketch::detail::g_peak = 0.0;
        for (int trial = 0; trial < 1500; ++trial) {
            sketch::oscillator_design<S> d;
            d.form      = sine ? shape::sine : static_cast<shape>(trial % 3);
            d.frequency = span * (uniform() - 0.5);
            d.phase     = uniform();
            d.width     = 0.02 + 0.96 * uniform();
            d.amplitude = static_cast<S>(0.1 + 0.9 * uniform());
            const double centre = 0.5 * span * (uniform() * 2.0 - 1.0), depth = 0.5 * span * uniform(), rate = uniform() * 0.5;
            const double source = uniform() * 0.4 * span;
            for (std::size_t i = 0; i < frames; ++i) {
                const double moved = noise ? span * (2.0 * uniform() - 1.0)
                                           : centre + depth * std::sin(6.283185307179586 * rate * static_cast<double>(i));
                f[i]               = static_cast<S>(moved);
                const double turns = source * static_cast<double>(i + 1);
                m[i]               = static_cast<S>(2.0 * (turns - std::floor(turns + 0.5)));
            }
            const catenae::span<S>       o(out);
            const catenae::span<const S> fc(f), mc(m);
            if (bits == 0) {
                const sketch::oscillator<S, 1, control::none>           g(d);
                typename sketch::oscillator<S, 1, control::none>::state st{};
                g.reset(st);
                g.generate(st, o);
            }
            else if (bits == 1) {
                const sketch::oscillator<S, 1, control::frequency>           g(d);
                typename sketch::oscillator<S, 1, control::frequency>::state st{};
                g.reset(st);
                g.generate(st, o, fc);
            }
            else if (bits == 2) {
                const sketch::oscillator<S, 1, control::sync>           g(d);
                typename sketch::oscillator<S, 1, control::sync>::state st{};
                g.reset(st);
                g.generate(st, o, mc);
            }
            else {
                const sketch::oscillator<S, 1, control::frequency | control::sync>           g(d);
                typename sketch::oscillator<S, 1, control::frequency | control::sync>::state st{};
                g.reset(st);
                g.generate(st, o, fc, mc);
            }
        }
        return sketch::detail::g_peak - 1.0;
    };
    const double free = sweep(false, 0, false, 1.0), fm = sweep(false, 1, false, 1.0), fm_noise = sweep(false, 1, true, 1.0);
    const double sync = sweep(false, 2, false, 1.0), both = sweep(false, 3, false, 1.0), both_noise = sweep(false, 3, true, 1.0);
    std::printf("  %-7s saw, pulse, triangle: free %+.2e  a frequency control: a sine %+.2e, noise %+.2e\n", name, free, fm, fm_noise);
    std::printf("  %-7s                       sync %+.2e  both: a sine %+.2e, noise %+.2e\n", "", sync, both, both_noise);
    const double worst = std::fmax(std::fmax(std::fmax(free, fm), std::fmax(fm_noise, sync)), std::fmax(both, both_noise));
    if (!(worst <= (sizeof(S) == 4 ? 2.4e-7 : 4.5e-16))) {
        fail(std::string("a straight shape passes its amplitude by more than a rounding in ") + name);
    }
    std::printf("  %-7s sine, synced, every frequency within", "");
    for (const double span : {0.125, 0.25, 0.5, 1.0}) {
        std::printf("  %.3g of Nyquist: %+.2e", span, sweep(true, 2, false, span));
    }
    std::printf("\n");
}

/// A design set between calls: what the old design's last edge left is added to the new design's
/// first frame. The largest sample before the clamp in the call after it, over the new amplitude,
/// less 1, and the same excess over the old amplitude.
template <typename S>
void redesign(const char* name) {
    constexpr std::size_t frames = 64;
    std::vector<S>        out(frames);
    g_random = 0x12345678u;
    double over_new = 0.0, over_old = 0.0, later = 0.0;
    for (int trial = 0; trial < 20000; ++trial) {
        sketch::oscillator_design<S> a, b;
        a.form      = static_cast<shape>(trial % 3);
        a.frequency = uniform() - 0.5;
        a.phase     = uniform();
        a.width     = 0.02 + 0.96 * uniform();
        a.amplitude = static_cast<S>(0.1 + 0.9 * uniform());
        b.form      = static_cast<shape>((trial / 3) % 3);
        b.frequency = uniform() - 0.5;
        b.width     = 0.02 + 0.96 * uniform();
        b.amplitude = static_cast<S>(0.1 + 0.9 * uniform());
        sketch::oscillator<S, 1, control::none>                 g(a);
        typename sketch::oscillator<S, 1, control::none>::state st{};
        g.reset(st);
        const std::size_t first = 1 + static_cast<std::size_t>(uniform() * 63.0);
        g.generate(st, catenae::span<S>(out.data(), first));
        g.set_design(b);
        sketch::detail::g_peak = 0.0;
        g.generate(st, catenae::span<S>(out.data(), 1));
        const double excess = sketch::detail::g_peak - 1.0;
        over_new            = std::fmax(over_new, excess);
        over_old            = std::fmax(over_old, excess * static_cast<double>(b.amplitude) / static_cast<double>(a.amplitude));
        sketch::detail::g_peak = 0.0;
        g.generate(st, catenae::span<S>(out.data(), frames));
        later = std::fmax(later, sketch::detail::g_peak - 1.0);
        for (std::size_t i = 0; i < frames; ++i) {
            if (!(std::fabs(static_cast<double>(out[i])) <= static_cast<double>(b.amplitude))) {
                fail(std::string("a sample after a design set between calls passes the clamp in ") + name);
            }
        }
    }
    std::printf("  %-7s the first frame after it: %+.2e of the new amplitude, %+.2e of the old; the 64 after: %+.2e\n", name, over_new,
                over_old, later);
    if (!(later <= (sizeof(S) == 4 ? 2.4e-7 : 4.5e-16))) {
        fail(std::string("a frame after the first passes the new amplitude in ") + name);
    }
}

} // namespace


int main(int argc, char** argv) {
    if (argc != 2) {
        std::printf("host_check VECTORS: the file model.py vectors writes\n");
        return 2;
    }
    const std::vector<vector_case> cases = read(argv[1]);
    if (cases.empty()) {
        std::printf("host_check: no case in %s\n", argv[1]);
        return 2;
    }
    against_the_model(cases);
    std::printf("\nwhat the model does not run\n");
    phasor_sync<double>("double");
    phasor_sync<float>("float");
    wild<double>("double");
    wild<float>("float");
    std::printf("\nthe largest sample before the clamp, over the amplitude, less 1: 1500 designs of 2048 frames a row, every\n"
                "frequency to half the rate either way, the control a sine at up to half the rate or noise over its whole range\n");
    peaks<double>("double");
    peaks<float>("float");
    std::printf("\na design set between calls, free: 20000 pairs of designs, the largest sample before the clamp, less 1\n");
    redesign<double>("double");
    redesign<float>("float");
    std::printf("\nbytes: the configuration and the state\n");
    std::printf("  float   free %zu and %zu  a frequency control and sync %zu and %zu  the design %zu  a phasor %zu and %zu\n",
                sizeof(sketch::oscillator<float, 2>), sizeof(sketch::oscillator<float, 2>::state),
                sizeof(sketch::oscillator<float, 2, control::frequency | control::sync>),
                sizeof(sketch::oscillator<float, 2, control::frequency | control::sync>::state), sizeof(sketch::oscillator_design<float>),
                sizeof(sketch::phasor<float>), sizeof(sketch::phasor<float>::state));
    std::printf("  double  free %zu and %zu  a frequency control and sync %zu and %zu  the design %zu  a phasor %zu and %zu\n",
                sizeof(sketch::oscillator<double, 2>), sizeof(sketch::oscillator<double, 2>::state),
                sizeof(sketch::oscillator<double, 2, control::frequency | control::sync>),
                sizeof(sketch::oscillator<double, 2, control::frequency | control::sync>::state), sizeof(sketch::oscillator_design<double>),
                sizeof(sketch::phasor<double>), sizeof(sketch::phasor<double>::state));
    std::printf("\n%s\n", g_failures == 0 ? "host_check: every case held" : "host_check: FAILED");
    return g_failures == 0 ? 0 : 1;
}
