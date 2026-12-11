/// @file host_check.cpp
/// Holds the C++ skeleton (oscillator_sketch.h) to the model (model.py): the two-point kernel in
/// double bit for bit, the sine and the four-point kernel within a stated difference, the float
/// kernels within theirs; then what the model does not run: where a controlled type rests, the free
/// sine against tone, a phasor's sync against the free oscillator, controls out of range, a run
/// divided into calls, the part of a frame after a restart, an edge a restarted frame begins on,
/// the largest sample before the clamp over twelve seeds, and a synced sine's largest against its
/// closed form. Throwaway.
//
// Copyright 2026 Timothy Place
//
//   python3 docs/sketches/oscillator/model.py vectors vectors.txt
//   build-oscillator/host_check vectors.txt
//
// Built with contraction off, as the battery is (CMakeLists.txt).

#define SKETCH_RECORD_PEAK 1

#include <algorithm>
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

#include "catenae/tone.h"
#include "oscillator_sketch.h"

namespace {

static_assert(sketch::known(sketch::oscillator_control::frequency | sketch::oscillator_control::sync), "both controls are known");
static_assert(!sketch::known(static_cast<sketch::oscillator_control>(4)), "a bit no control has is refused");

constexpr double k_cycle = 4294967296.0;

using control = sketch::oscillator_control;
using shape   = sketch::oscillator_shape;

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
    d.shape     = c.form;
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

std::uint32_t g_random = 0x12345678u;

double uniform() { // xorshift32, on [0, 1)
    g_random ^= g_random << 13;
    g_random ^= g_random >> 17;
    g_random ^= g_random << 5;
    return static_cast<double>(g_random) / k_cycle;
}

template <typename S>
bool same_bits(const S* a, const S* b, std::size_t count) {
    return std::memcmp(a, b, count * sizeof(S)) == 0;
}

/// One design through one type, divided into calls: policy 0 is one call, 1 a frame a call, 2 calls of
/// 1 to 17 frames drawn from `seed`.
template <typename S, control Control>
void drive(const sketch::oscillator_design<S>& d, const std::vector<S>& f, const std::vector<S>& m, std::vector<S>& out, int policy,
           std::uint32_t seed = 1u) {
    using type = sketch::oscillator<S, 1, Control>;
    const type           g(d);
    typename type::state st{};
    g.reset(st);
    for (std::size_t at = 0; at < out.size();) {
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        const std::size_t            most  = policy == 0 ? out.size() : (policy == 1 ? 1u : 1u + seed % 17u);
        const std::size_t            count = std::min<std::size_t>(most, out.size() - at);
        const catenae::span<S>       o(out.data() + at, count);
        const catenae::span<const S> fc(f.data() + at, count), mc(m.data() + at, count);
        if constexpr (Control == control::none) {
            g.generate(st, o);
        }
        else if constexpr (Control == control::frequency) {
            g.generate(st, o, fc);
        }
        else if constexpr (Control == control::sync) {
            g.generate(st, o, mc);
        }
        else {
            g.generate(st, o, fc, mc);
        }
        at += count;
    }
}

template <typename S>
void drive_bits(int bits, const sketch::oscillator_design<S>& d, const std::vector<S>& f, const std::vector<S>& m, std::vector<S>& out,
                int policy, std::uint32_t seed = 1u) {
    switch (bits) {
    case 0:
        return drive<S, control::none>(d, f, m, out, policy, seed);
    case 1:
        return drive<S, control::frequency>(d, f, m, out, policy, seed);
    case 2:
        return drive<S, control::sync>(d, f, m, out, policy, seed);
    default:
        return drive<S, control::frequency | control::sync>(d, f, m, out, policy, seed);
    }
}

/// Where a controlled type rests (the audit's finding 1, Q1): the held form from a reset against
/// generate with each control repeating its rest value, and the controlled type's increment against
/// the free type's.
template <typename S>
void rest(const char* name) {
    using free_t   = sketch::oscillator<S, 1, control::none>;
    using fm_t     = sketch::oscillator<S, 1, control::frequency>;
    using both_t   = sketch::oscillator<S, 1, control::frequency | control::sync>;
    using phasor_t = sketch::phasor<S, sketch::phasor_control::frequency>;
    constexpr std::size_t frames = 64;
    std::size_t           designs = 0, same = 0, held = 0;
    std::int64_t          furthest = 0;
    double                furthest_hz = 0.0;
    S                     a[frames], b[frames], c[frames];
    const S               still[frames] = {};
    for (const double rate : {44100.0, 48000.0, 96000.0}) {
        for (int hz = 20; hz <= 20000; ++hz) {
            sketch::oscillator_design<S> d;
            d.shape     = static_cast<shape>(hz % 4);
            d.frequency = static_cast<double>(hz) / rate;
            d.width     = 0.3;
            const free_t       free(d);
            const fm_t         fm(d);
            const both_t       both(d);
            const phasor_t     source(sketch::phasor_design{d.frequency, 0.25});
            const std::int64_t apart = std::llabs(static_cast<std::int64_t>(fm.increment()) - static_cast<std::int64_t>(free.increment()));
            ++designs;
            same += apart == 0 ? 1u : 0u;
            furthest    = std::max(furthest, apart);
            furthest_hz = std::fmax(furthest_hz, static_cast<double>(apart) / k_cycle * rate);
            bool ok     = fm.increment() == both.increment() && fm.increment() == source.increment();
            {
                typename fm_t::state s1{}, s2{};
                fm.reset(s1);
                fm.reset(s2);
                std::fill(c, c + frames, fm.rest_frequency());
                fm.generate_held(s1, catenae::span<S>(a, frames));
                fm.generate(s2, catenae::span<S>(b, frames), catenae::span<const S>(c, frames));
                ok = ok && same_bits(a, b, frames);
            }
            {
                typename both_t::state s1{}, s2{};
                both.reset(s1);
                both.reset(s2);
                both.generate_held(s1, catenae::span<S>(a, frames));
                both.generate(s2, catenae::span<S>(b, frames), catenae::span<const S>(c, frames), catenae::span<const S>(still, frames));
                ok = ok && same_bits(a, b, frames);
            }
            {
                typename phasor_t::state s1{}, s2{};
                source.reset(s1);
                source.reset(s2);
                source.generate_held(s1, catenae::span<S>(a, frames));
                source.generate(s2, catenae::span<S>(b, frames), catenae::span<const S>(c, frames));
                ok = ok && same_bits(a, b, frames);
            }
            held += ok ? 1u : 0u;
        }
    }
    std::printf("  %-7s the held form from a reset is generate with each control repeating its rest value, bit for bit, at %zu of\n"
                "          %zu designs; the controlled type's increment is the free type's at %zu, at most %lld words from it, %.3f mHz\n",
                name, held, designs, same, static_cast<long long>(furthest), furthest_hz * 1000.0);
    if (held != designs || (sizeof(S) == 8 && same != designs) || furthest > 64) {
        fail(std::string("where a controlled type rests in ") + name);
    }
    // a design set after a reset and before any frame: the held frames run at the new design's rest
    sketch::oscillator_design<S> d;
    d.frequency = 0.01;
    fm_t                 g(d);
    typename fm_t::state st{};
    g.reset(st);
    d.frequency = 0.125;
    g.set_design(d);
    const std::uint32_t before = st.phase;
    g.generate_held(st, catenae::span<S>(a, frames));
    if (st.phase - before != static_cast<std::uint32_t>(frames) * 0x20000000u) {
        fail(std::string("a design set before any frame is not where the held form rests in ") + name);
    }
}

/// The free sine against the library's tone (the audit's finding 6, Q6): every frame's bits.
template <typename S>
void against_tone(const char* name) {
    constexpr std::size_t frames = 64;
    const double          inf = std::numeric_limits<double>::infinity(), nan = std::numeric_limits<double>::quiet_NaN();
    S                     a[frames], b[frames];
    const auto differs = [&](double frequency, double phase, S amplitude) {
        sketch::oscillator_design<S> d;
        d.shape     = shape::sine;
        d.frequency = frequency;
        d.phase     = phase;
        d.amplitude = amplitude;
        const sketch::oscillator<S, 1>           g(d);
        const catenae::tone<S, 1>                t(frequency, amplitude, phase);
        typename sketch::oscillator<S, 1>::state gs{};
        typename catenae::tone<S, 1>::state      ts{};
        g.reset(gs);
        t.reset(ts);
        g.generate(gs, catenae::span<S>(a, frames));
        t.generate(ts, catenae::span<S>(b, frames));
        return !same_bits(a, b, frames);
    };
    std::size_t stated = 0, stated_differ = 0, random_differ = 0;
    for (const double frequency : {0.01, 0.25, 0.49999, -0.25, -0.5, 0.5, 0.75, 1.25, inf, -inf, nan, -1.0 / 8589934592.0, 1e9, -1e9, 3e9}) {
        ++stated;
        stated_differ += differs(frequency, 0.0, S(1)) ? 1u : 0u;
    }
    g_random = 0x12345678u;
    constexpr int designs = 200000;
    for (int trial = 0; trial < designs; ++trial) {
        const double frequency = 4.0 * uniform() - 2.0, phase = 4.0 * uniform() - 2.0;
        random_differ += differs(frequency, phase, static_cast<S>(2.0 * uniform() - 1.0)) ? 1u : 0u;
    }
    std::printf("  %-7s the free sine against tone, %zu frames a design: %zu of %zu stated designs differ (a half and past it, either\n"
                "          infinity, not a number, 2^-33 backwards, 1e9), and %zu of %d with a frequency and a phase of -2 to 2 cycles\n",
                name, frames, stated_differ, stated, random_differ, designs);
    if (stated_differ != 0 || random_differ != 0) {
        fail(std::string("the free sine is not tone in ") + name);
    }
}

/// A phasor's phase as a sync source: the synced oscillator against the free one of the phasor's design
/// (the audit's finding 18). An edge after a restart is a word of the phasor's phase from the free
/// oscillator's, so the two samples at an edge move by about the amplitude times 2 over the increment in
/// words, and in float, whose phasor has 24 bits, by 512 over it.
template <typename S>
void phasor_sync(const char* name) {
    constexpr std::size_t frames = 8192;
    std::printf("  %-7s cycles a frame       2 over the increment%s   saw       pulse     triangle  sine\n", name,
                sizeof(S) == 4 ? ", times 256" : "           ");
    for (const double frequency : {55.0 / 48000.0, 440.0 / 48000.0, 0.009033203125, 0.0146728515625, 1760.0 / 48000.0, 0.1, 7040.0 / 48000.0, 0.37}) {
        double worst[4] = {};
        double words    = 0.0;
        for (int k = 0; k < 4; ++k) {
            sketch::oscillator_design<S> d;
            d.shape     = static_cast<shape>(k);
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
            std::vector<S> x(frames), y(frames), m(frames);
            source.generate(p, catenae::span<S>(m));
            free.generate(a, catenae::span<S>(x));
            synced.generate(b, catenae::span<S>(y), catenae::span<const S>(m));
            for (std::size_t i = 0; i < x.size(); ++i) {
                worst[k] = std::fmax(worst[k], std::fabs(static_cast<double>(x[i]) - static_cast<double>(y[i])));
            }
            words = static_cast<double>(free.increment());
        }
        const double about = (sizeof(S) == 4 ? 512.0 : 2.0) / words;
        std::printf("          %-20.13g %-31.2e %.2e  %.2e  %.2e  %.2e\n", frequency, about, worst[0], worst[1], worst[2], worst[3]);
        if (!(worst[0] <= 4.0 * about && worst[1] <= 4.0 * about && worst[2] <= (sizeof(S) == 4 ? 2e-6 : 1e-8) &&
              worst[3] <= (sizeof(S) == 4 ? 2e-6 : 1e-8))) {
            fail(std::string("phasor sync in ") + name);
        }
    }
}

/// Controls out of range and not numbers, a width that is not a number and a negative amplitude (Q8),
/// and a sync source within a word of 0 (the audit's finding 20).
template <typename S>
void wild(const char* name) {
    const S nan = std::numeric_limits<S>::quiet_NaN(), inf = std::numeric_limits<S>::infinity();
    bool    ok  = sketch::detail::increment_of(nan) == 0 && sketch::detail::increment_of(inf) == 0x7FFFFFFF &&
                  sketch::detail::increment_of(-inf) == -0x7FFFFFFF - 1 && sketch::detail::increment_of(S(1)) == 0x7FFFFFFF &&
                  sketch::detail::increment_of(S(-1)) == -0x7FFFFFFF - 1 && sketch::detail::increment_of(S(3)) == 0x7FFFFFFF &&
                  sketch::detail::increment_of(S(0.5)) == 0x40000000 && sketch::detail::increment_of(S(-0.5)) == -0x40000000;
    // a phase wraps, and one that is not finite is the range's lowest
    ok = ok && sketch::detail::phase_of(nan) == -0x7FFFFFFF - 1 && sketch::detail::phase_of(inf) == -0x7FFFFFFF - 1 &&
         sketch::detail::phase_of(-inf) == -0x7FFFFFFF - 1 && sketch::detail::phase_of(S(1)) == -0x7FFFFFFF - 1 &&
         sketch::detail::phase_of(S(-1)) == -0x7FFFFFFF - 1 && sketch::detail::phase_of(S(1.5)) == -0x40000000 &&
         sketch::detail::phase_of(S(-1.5)) == 0x40000000 && sketch::detail::phase_of(S(2.25)) == 0x20000000 &&
         sketch::detail::phase_of(S(0.5)) == 0x40000000;
    // the sync source's test is on the words: a value within a word below 0 is the word 0
    ok = ok && sketch::detail::phase_of(S(-1e-9)) == -2 && sketch::detail::phase_of(S(-4e-10)) == 0;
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
    // a width that is not a number is the range's lowest
    std::vector<S> f(1024), m(1024), x(1024), y(1024);
    for (std::size_t i = 0; i < m.size(); ++i) {
        const double turns = 0.0123 * static_cast<double>(i + 1);
        m[i]               = static_cast<S>(2.0 * (turns - std::floor(turns + 0.5)));
    }
    sketch::oscillator_design<S> lowest, not_a_number;
    lowest.shape = not_a_number.shape = shape::pulse;
    lowest.frequency = not_a_number.frequency = 0.0371;
    lowest.width                              = 0.0;
    not_a_number.width                        = std::numeric_limits<double>::quiet_NaN();
    drive<S, control::none>(lowest, f, m, x, 0);
    drive<S, control::none>(not_a_number, f, m, y, 0);
    ok = ok && same_bits(x.data(), y.data(), x.size());
    // a negative amplitude inverts the shape: each sample is the positive one's negation
    for (int k = 0; k < 4; ++k) {
        for (int bits : {0, 2}) {
            sketch::oscillator_design<S> up;
            up.shape     = static_cast<shape>(k);
            up.frequency = 0.0371;
            up.width     = 0.3;
            up.amplitude = S(0.5);
            sketch::oscillator_design<S> down = up;
            down.amplitude                    = S(-0.5);
            drive_bits<S>(bits, up, f, m, x, 0);
            drive_bits<S>(bits, down, f, m, y, 0);
            for (std::size_t i = 0; i < x.size(); ++i) {
                ok = ok && y[i] == -x[i] && std::fabs(static_cast<double>(x[i])) <= 0.5;
            }
        }
    }
    std::printf("  %-7s controls out of range and not numbers, the held form, a width that is not a number, a negative amplitude: %s\n", name,
                ok ? "as the design has them" : "NOT");
    if (!ok) {
        fail(std::string("wild controls in ") + name);
    }
    // A sync source at exactly half the rate moves half a cycle a frame, which the short way round is
    // backwards, and restarts nothing: the synced saw is the free one bit for bit. Short of half a
    // cycle by more than the phasor's step (a word in double, 256 in float) it is seen and restarts
    // every second frame, so a slow saw stays within two frames' rise of its start.
    const std::uint32_t short_by[3] = {0u, 1u, 512u};
    bool                free_at[3]  = {}, held_at[3] = {};
    for (int k = 0; k < 3; ++k) {
        sketch::oscillator_design<S> slow;
        slow.frequency = 1.0 / 4096.0;
        const sketch::oscillator<S, 1, control::none>           free(slow);
        const sketch::oscillator<S, 1, control::sync>           synced(slow);
        const sketch::phasor<S>                                 source(0.5 - static_cast<double>(short_by[k]) / 4294967296.0);
        typename sketch::oscillator<S, 1, control::none>::state a{};
        typename sketch::oscillator<S, 1, control::sync>::state b{};
        typename sketch::phasor<S>::state                       q{};
        free.reset(a);
        synced.reset(b);
        source.reset(q);
        std::vector<S> phase(200), saw(200), alone(200);
        source.generate(q, catenae::span<S>(phase));
        synced.generate(b, catenae::span<S>(saw), catenae::span<const S>(phase));
        free.generate(a, catenae::span<S>(alone));
        free_at[k] = same_bits(saw.data(), alone.data(), saw.size());
        held_at[k] = true;
        for (std::size_t i = 0; i < saw.size(); ++i) {
            held_at[k] = held_at[k] && static_cast<double>(saw[i]) <= -1.0 + 4.0 * 2.0 / 4096.0;
        }
    }
    std::printf("  %-7s a sync source at half the rate: the synced saw is the free one %s; a word short of it: %s; 512 words short: %s\n", name,
                free_at[0] ? "bit for bit" : "NOT", held_at[1] ? "restarted every second frame" : (free_at[1] ? "not seen" : "neither"),
                held_at[2] ? "restarted every second frame" : (free_at[2] ? "not seen" : "neither"));
    // in float the phasor's 24 bits make a source a word short of half the rate move exactly half a cycle
    if (!free_at[0] || !held_at[2] || (sizeof(S) == 8 ? !held_at[1] : !free_at[1])) {
        fail(std::string("a sync source at half the rate in ") + name);
    }
}

/// A run divided into calls (the audit's finding 19): one call, a frame a call and calls of 1 to 17
/// frames write the same bits. And what a straight design leaves a sine (finding 21).
template <typename S>
void calls(const char* name) {
    constexpr std::size_t frames = 256;
    std::vector<S>        f(frames), m(frames), one(frames), single(frames), some(frames);
    g_random = 0x12345678u;
    std::size_t runs = 0, differ = 0;
    for (int trial = 0; trial < 20000; ++trial) {
        sketch::oscillator_design<S> d;
        d.shape     = static_cast<shape>(trial % 4);
        d.frequency = trial % 7 == 0 ? 0.0 : uniform() - 0.5;
        d.phase     = trial % 5 == 0 ? 0.5 : (trial % 11 == 0 ? 0.0 : uniform());
        d.width     = 0.02 + 0.96 * uniform();
        d.amplitude = static_cast<S>(0.1 + 0.9 * uniform());
        const double centre = uniform() * 2.0 - 1.0, depth = uniform(), rate = uniform() * 0.5, source = uniform() - 0.5;
        for (std::size_t i = 0; i < frames; ++i) {
            f[i]               = static_cast<S>(centre + depth * std::sin(6.283185307179586 * rate * static_cast<double>(i)));
            const double turns = source * static_cast<double>(i + 1);
            m[i]               = trial % 13 == 0 && i % 3 == 0 ? S(0) : static_cast<S>(2.0 * (turns - std::floor(turns + 0.5)));
        }
        for (int bits = 0; bits < 4; ++bits) {
            drive_bits<S>(bits, d, f, m, one, 0);
            drive_bits<S>(bits, d, f, m, single, 1);
            drive_bits<S>(bits, d, f, m, some, 2, g_random | 1u);
            ++runs;
            differ += same_bits(one.data(), single.data(), frames) && same_bits(one.data(), some.data(), frames) ? 0u : 1u;
        }
    }
    // the audit's case: a sine at a frequency of 0 and a phase of half a cycle, restarted in its second frame
    sketch::oscillator_design<S> d;
    d.shape     = shape::sine;
    d.frequency = 0.0;
    d.phase     = 0.5;
    std::vector<S> sync{S(-0.5), S(0.25), S(0.5), S(0.75)}, none(4), whole(4), each(4);
    drive<S, control::sync>(d, none, sync, whole, 0);
    drive<S, control::sync>(d, none, sync, each, 1);
    const bool zero = same_bits(whole.data(), each.data(), 4);
    std::printf("  %-7s one call, a frame a call and calls of 1 to 17 frames: %zu of %zu runs differ in a bit; a sine at rest restarted\n"
                "          in its second frame writes %s\n",
                name, differ, runs, zero ? "the same zeros either way" : "ZEROS OF TWO SIGNS");
    if (differ != 0 || !zero) {
        fail(std::string("a run divided into calls in ") + name);
    }
    // a saw's edge leaves something for the next frame; a sine set between calls takes it in its first
    sketch::oscillator_design<S> saw;
    saw.frequency = 0.25;
    saw.phase     = 0.875;
    sketch::oscillator<S, 1>                 g(saw);
    typename sketch::oscillator<S, 1>::state st{};
    g.reset(st);
    S out[8];
    g.generate(st, catenae::span<S>(out, 1));
    const double left = static_cast<double>(st.carry);
    sketch::oscillator_design<S> sine;
    sine.shape     = shape::sine;
    sine.frequency = 0.01;
    g.set_design(sine);
    g.generate(st, catenae::span<S>(out, 8));
    std::printf("  %-7s a saw leaves %+.6f for its next frame; after a call of a sine set in its place the state holds %+.6f\n", name, left,
                static_cast<double>(st.carry));
    if (left == 0.0 || st.carry != S(0)) {
        fail(std::string("what a straight design leaves a sine in ") + name);
    }
}

/// The part of a restarted frame after its restart (the audit's note 37): what the format makes of the
/// fraction times the increment, against the exact quotient rounded toward zero.
template <typename S>
void after_part(const char* name) {
    using synced = sketch::oscillator<S, 1, control::sync>;
    for (int whole = 0; whole < 2; ++whole) {
    g_random = 0x12345678u;
    std::size_t  restarts = 0, more = 0, less = 0;
    std::int64_t furthest_more = 0, furthest_less = 0;
    for (int trial = 0; trial < 2000000; ++trial) {
        const double size  = std::exp(std::log(2147483647.0) * uniform());
        std::int64_t words = std::max<std::int64_t>(1, std::min<std::int64_t>(2147483647, static_cast<std::int64_t>(size)));
        S            sync[2] = {static_cast<S>(-0.999 * uniform()), static_cast<S>(0.999 * uniform())};
        if (whole != 0) {
            // the musical case: the source a phasor's, wrapping in this frame, and the oscillator at 1 to 8 times its frequency
            const std::int64_t source = std::max<std::int64_t>(256, words / 8) & ~std::int64_t{255};
            const std::int64_t before = static_cast<std::int64_t>(uniform() * static_cast<double>(source)) & ~std::int64_t{255};
            words                     = source * (1 + trial % 8);
            sync[0]                   = static_cast<S>(-static_cast<double>(before) / 2147483648.0);
            sync[1]                   = static_cast<S>(static_cast<double>(source - before) / 2147483648.0);
        }
        const std::int64_t inc = trial % 2 == 0 ? words : -words;
        sketch::oscillator_design<S> d;
        d.frequency = static_cast<double>(inc) / k_cycle;
        const synced           g(d);
        typename synced::state st{};
        g.reset(st);
        const std::int64_t m0 = sketch::detail::phase_of(sync[0]), m1 = sketch::detail::phase_of(sync[1]);
        if (!(m0 < 0 && m1 >= 0 && m1 - m0 < 2147483648ll)) {
            continue;
        }
        S out[2];
        g.generate(st, catenae::span<S>(out, 2), catenae::span<const S>(sync, 2));
        const std::int64_t part  = inc >= 0 ? static_cast<std::int64_t>(st.phase) : static_cast<std::int64_t>(0u - st.phase);
        const std::int64_t exact = m1 * words / (m1 - m0);
        ++restarts;
        if (part > exact) {
            ++more;
            furthest_more = std::max(furthest_more, part - exact);
        }
        else if (part < exact) {
            ++less;
            furthest_less = std::max(furthest_less, exact - part);
        }
        if (part > words) {
            fail(std::string("the part after a restart is more than the increment in ") + name);
        }
    }
    std::printf("  %-7s the part of a frame after its restart, against the exact quotient rounded toward zero, %s,\n"
                "          %zu restarts: more in %zu, by up to %lld words; less in %zu, by up to %lld\n",
                name, whole != 0 ? "the source a phasor's and the oscillator at 1 to 8 times it" : "every increment and any source",
                restarts, more, static_cast<long long>(furthest_more), less, static_cast<long long>(furthest_less));
    }
}

/// A restarted frame that begins on an edge (the audit's finding 2, Q2): the oscillator reaches an edge
/// exactly as a frame begins and is restarted in that frame. The largest sample before the clamp, over
/// the amplitude, less 1, by the size of the increment and its direction.
template <typename S>
void edge_restart(const char* name) {
    struct band {
        std::uint32_t low, high;
        const char*   text;
    };
    const band bands[] = {{1u, 16u, "1 to 16 words"}, {17u, 1000u, "17 to 1000"}, {1001u, 1u << 20, "1001 to 2^20"}, {(1u << 20) + 1u, 0x7FFFFFFFu, "above 2^20"}};
    g_random = 0x12345678u;
    constexpr int designs = 100000;
    double        all     = 0.0;
    for (const band& range : bands) {
        double worst[2][2] = {{-1.0, -1.0}, {-1.0, -1.0}}; // [a sync source alone, a frequency control reversing there][backwards, forwards]
        for (int trial = 0; trial < designs; ++trial) {
            const double size  = static_cast<double>(range.low) * std::exp(std::log(static_cast<double>(range.high) / static_cast<double>(range.low)) * uniform());
            const auto   words = std::max(range.low, std::min(range.high, static_cast<std::uint32_t>(size + 0.5)));
            const shape  form  = static_cast<shape>(trial % 3);
            const std::uint32_t width = form == shape::triangle ? 0x80000000u : static_cast<std::uint32_t>((0.02 + 0.96 * uniform()) * k_cycle);
            const std::uint32_t edge  = form == shape::saw || (trial / 3) % 2 == 0 ? 0u : width;
            const std::uint32_t ahead = 1u + static_cast<std::uint32_t>(uniform() * 3.0); // the frames before the one that begins on the edge
            const double        dm = trial % 4 == 0 ? 0.25 * static_cast<double>(trial % 5) : uniform(), reach = 0.05 + 0.9 * uniform();
            const double        amplitude = 0.1 + 0.9 * uniform();
            std::vector<S>      out(ahead + 3u), sync(out.size(), static_cast<S>(-(1.0 - 0.999 * dm) * reach)), f(out.size());
            sync[ahead] = static_cast<S>(0.999 * dm * reach);
            for (std::size_t i = ahead + 1u; i < sync.size(); ++i) {
                sync[i] = S(0.96);
            }
            for (int direction = 0; direction < 2; ++direction) {
                const std::uint32_t step = direction == 0 ? 0u - words : words; // the increment as a word
                sketch::oscillator_design<S> d;
                d.shape     = form;
                d.width     = static_cast<double>(width) / k_cycle;
                d.amplitude = static_cast<S>(amplitude);
                d.frequency = (direction == 0 ? -1.0 : 1.0) * static_cast<double>(words) / k_cycle;
                // a sync source alone: `ahead` frames of the increment end on the edge
                d.phase = static_cast<double>(static_cast<std::uint32_t>(edge - step * ahead)) / k_cycle;
                sketch::detail::g_peak = 0.0;
                drive<S, control::sync>(d, f, sync, out, 0);
                worst[0][direction] = std::fmax(worst[0][direction], sketch::detail::g_peak - 1.0);
                // a frequency control too: `ahead` frames the other way end on the edge, and it turns there
                const double c = (direction == 0 ? -1.0 : 1.0) * static_cast<double>(words) / 2147483648.0;
                for (std::size_t i = 0; i < f.size(); ++i) {
                    f[i] = static_cast<S>(i < ahead ? -c : c);
                }
                d.phase = static_cast<double>(static_cast<std::uint32_t>(edge + step * ahead)) / k_cycle;
                sketch::detail::g_peak = 0.0;
                drive<S, control::frequency | control::sync>(d, f, sync, out, 0);
                worst[1][direction] = std::fmax(worst[1][direction], sketch::detail::g_peak - 1.0);
            }
        }
        std::printf("  %-7s %-14s a sync source: backwards %+.3e, forwards %+.3e   turning there too: %+.3e, %+.3e\n", name, range.text,
                    worst[0][0], worst[0][1], worst[1][0], worst[1][1]);
        all = std::fmax(all, std::fmax(std::fmax(worst[0][0], worst[0][1]), std::fmax(worst[1][0], worst[1][1])));
    }
    if (!(all <= (sizeof(S) == 4 ? 2.4e-7 : 1e-8))) {
        fail(std::string("a restarted frame that begins on an edge passes its amplitude in ") + name);
    }
}

/// The largest sample before the clamp, over the amplitude, less 1: the straight shapes, and the sine.
/// Twelve seeds (the audit's finding 17); the sync source runs either way to half the rate, a control is
/// exactly 1 or -1 on some frames, and each design is divided into calls of 1 to 17 frames.
template <typename S>
void peaks(const char* name) {
    constexpr std::size_t frames = 2048;
    constexpr int         seeds  = 12;
    std::vector<S>        out(frames), f(frames), m(frames);
    const auto sweep = [&](bool sine, int bits, bool noise, double span) {
        sketch::detail::g_peak = 0.0;
        for (int trial = 0; trial < 1500; ++trial) {
            sketch::oscillator_design<S> d;
            d.shape     = sine ? shape::sine : static_cast<shape>(trial % 3);
            d.frequency = span * (uniform() - 0.5);
            d.phase     = uniform();
            d.width     = 0.02 + 0.96 * uniform();
            d.amplitude = static_cast<S>(0.1 + 0.9 * uniform());
            const double centre = 0.5 * span * (uniform() * 2.0 - 1.0), depth = 0.5 * span * uniform(), rate = uniform() * 0.5;
            const double source = (uniform() - 0.5) * span;
            for (std::size_t i = 0; i < frames; ++i) {
                double moved = noise ? span * (2.0 * uniform() - 1.0) : centre + depth * std::sin(6.283185307179586 * rate * static_cast<double>(i));
                if (noise && span == 1.0 && i % 61 == 0) {
                    moved = i % 122 == 0 ? 1.0 : -1.0;
                }
                f[i]               = static_cast<S>(moved);
                const double turns = source * static_cast<double>(i + 1);
                m[i]               = static_cast<S>(2.0 * (turns - std::floor(turns + 0.5)));
            }
            drive_bits<S>(bits, d, f, m, out, 2, g_random | 1u);
        }
        return sketch::detail::g_peak - 1.0;
    };
    double straight[6] = {-1.0, -1.0, -1.0, -1.0, -1.0, -1.0};
    double low[4] = {9.0, 9.0, 9.0, 9.0}, high[4] = {};
    const double spans[4] = {0.125, 0.25, 0.5, 1.0};
    for (int seed = 0; seed < seeds; ++seed) {
        g_random = 0x12345678u + static_cast<std::uint32_t>(seed) * 0x9E3779B9u; // each format sees the same designs
        const double got[6] = {sweep(false, 0, false, 1.0), sweep(false, 1, false, 1.0), sweep(false, 1, true, 1.0),
                               sweep(false, 2, false, 1.0), sweep(false, 3, false, 1.0), sweep(false, 3, true, 1.0)};
        for (int i = 0; i < 6; ++i) {
            straight[i] = std::fmax(straight[i], got[i]);
        }
        for (int i = 0; i < 4; ++i) {
            const double v = sweep(true, 2, false, spans[i]);
            low[i]         = std::fmin(low[i], v);
            high[i]        = std::fmax(high[i], v);
        }
    }
    std::printf("  %-7s saw, pulse, triangle: free %+.2e  a frequency control: a sine %+.2e, noise %+.2e\n", name, straight[0], straight[1],
                straight[2]);
    std::printf("  %-7s                       sync %+.2e  both: a sine %+.2e, noise %+.2e\n", "", straight[3], straight[4], straight[5]);
    const double worst = *std::max_element(straight, straight + 6);
    if (!(worst <= (sizeof(S) == 4 ? 2.4e-7 : 4.5e-16))) {
        fail(std::string("a straight shape passes its amplitude by more than a rounding in ") + name);
    }
    std::printf("  %-7s sine, synced, the least and the most of the seeds, every frequency within", "");
    for (int i = 0; i < 4; ++i) {
        std::printf("  %.3g of Nyquist: %.4f to %.4f", spans[i], low[i], high[i]);
    }
    std::printf("\n");
}

/// A synced sine's largest before the clamp against its closed form (the audit's finding 3, Q3): with
/// every frequency within c of Nyquist, sqrt(1 + (pi c)^2 / 9) - 1 of the amplitude. A grid of every
/// phase the frame before the restart starts at, every phase the design restarts to, and eight places
/// in the frame (64 for a design of phase 0), the oscillator a word inside the limit either way.
template <typename S>
void sine_restart(const char* name) {
    using synced = sketch::oscillator<S, 1, control::sync>;
    constexpr int grid = 512;
    std::printf("  %-7s every frequency within", name);
    for (const double c : {0.125, 0.25, 0.5, 1.0}) {
        const double w = 3.14159265358979323846 * c, closed = std::sqrt(1.0 + w * w / 9.0) - 1.0;
        double       any = 0.0, at_zero = 0.0;
        for (int direction = 0; direction < 2; ++direction) {
            for (int i = 0; i < grid; ++i) {
                sketch::oscillator_design<S> d;
                d.shape     = shape::sine;
                d.frequency = (direction == 0 ? 1.0 : -1.0) * (0.5 * c - 1.0 / k_cycle);
                d.phase     = static_cast<double>(i) / grid;
                const synced g(d);
                const int places = i == 0 ? 64 : 8; // a design of phase 0 alone is a column of its own: a finer search
                for (int j = 0; j < grid; ++j) {
                    for (int k = 0; k < places; ++k) {
                        const double           dm = static_cast<double>(k) / places;
                        typename synced::state st{};
                        g.reset(st);
                        st.phase = static_cast<std::uint32_t>(j) * static_cast<std::uint32_t>(k_cycle / grid); // where the frame before starts
                        S       out[3];
                        const S sync[3] = {static_cast<S>(-(1.0 - dm) * 0.5), static_cast<S>(dm * 0.5), S(0.75)};
                        sketch::detail::g_peak = 0.0;
                        g.generate(st, catenae::span<S>(out, 3), catenae::span<const S>(sync, 3));
                        any = std::fmax(any, sketch::detail::g_peak - 1.0);
                        if (i == 0) {
                            at_zero = std::fmax(at_zero, sketch::detail::g_peak - 1.0);
                        }
                    }
                }
            }
        }
        std::printf("  %.3g of Nyquist: %.4f (closed form %.4f; a design of phase 0, %.4f)", c, any, closed, at_zero);
        if (!(any <= closed + 1e-6) || !(any >= 0.99 * closed)) {
            fail(std::string("a synced sine's largest is not its closed form in ") + name);
        }
    }
    std::printf("\n");
}

/// A design set between calls: what the old design's last edge left is added to the new design's
/// first frame. The largest sample before the clamp in the call after it, over the new amplitude,
/// less 1, and the same excess over the old amplitude. Twelve seeds, the least and the most.
template <typename S>
void redesign(const char* name) {
    constexpr std::size_t frames = 64;
    std::vector<S>        out(frames);
    double                new_low = 1e9, new_high = 0.0, old_low = 1e9, old_high = 0.0, later = 0.0;
    for (int seed = 0; seed < 12; ++seed) {
        g_random        = 0x12345678u + static_cast<std::uint32_t>(seed) * 0x9E3779B9u;
        double over_new = 0.0, over_old = 0.0;
        for (int trial = 0; trial < 20000; ++trial) {
            sketch::oscillator_design<S> a, b;
            a.shape     = static_cast<shape>(trial % 3);
            a.frequency = uniform() - 0.5;
            a.phase     = uniform();
            a.width     = 0.02 + 0.96 * uniform();
            a.amplitude = static_cast<S>(0.1 + 0.9 * uniform());
            b.shape     = static_cast<shape>((trial / 3) % 3);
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
        new_low  = std::fmin(new_low, over_new);
        new_high = std::fmax(new_high, over_new);
        old_low  = std::fmin(old_low, over_old);
        old_high = std::fmax(old_high, over_old);
    }
    std::printf("  %-7s the first frame after it: %.2f to %.2f of the new amplitude, %.3f to %.3f of the old; the 64 after: %+.2e\n", name,
                new_low, new_high, old_low, old_high, later);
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
    std::printf("\nwhere a controlled type rests: whole hertz from 20 to 20000 at 44.1, 48 and 96 kHz, 64 frames a design, an oscillator\n"
                "with a frequency control, one with a sync source too, and a phasor with a frequency control\n");
    rest<double>("double");
    rest<float>("float");
    std::printf("\nwhat the model does not run\n");
    against_tone<double>("double");
    against_tone<float>("float");
    wild<double>("double");
    wild<float>("float");
    calls<double>("double");
    calls<float>("float");
    after_part<double>("double");
    after_part<float>("float");
    std::printf("\nsynced to a phasor of its own design, against itself free: the largest difference over 8192 frames\n");
    phasor_sync<double>("double");
    phasor_sync<float>("float");
    std::printf("\na restarted frame that begins on an edge: the largest sample before the clamp, over the amplitude, less 1; 100000 designs\n"
                "a row, a saw, a pulse and a triangle, on either edge, each run backwards and forwards\n");
    edge_restart<double>("double");
    edge_restart<float>("float");
    std::printf("\nthe largest sample before the clamp, over the amplitude, less 1: twelve seeds of 1500 designs of 2048 frames a row, in calls\n"
                "of 1 to 17 frames, every frequency to half the rate either way, the control a sine at up to half the rate or noise over\n"
                "its whole range and at its ends, the sync source to half the rate either way\n");
    peaks<double>("double");
    peaks<float>("float");
    std::printf("\na synced sine's largest before the clamp, over the amplitude, less 1: a grid of 512 phases before the restart, 512 the\n"
                "design restarts to and 8 places in the frame, forwards and backwards\n");
    sine_restart<double>("double");
    sine_restart<float>("float");
    std::printf("\na design set between calls, free: twelve seeds of 20000 pairs of designs, the largest sample before the clamp, less 1,\n"
                "the least and the most of the seeds\n");
    redesign<double>("double");
    redesign<float>("float");
    std::printf("\nbytes: the configuration and the state\n");
    std::printf("  float   free %zu and %zu  a frequency control and sync %zu and %zu  the design %zu  a phasor %zu and %zu, its design %zu\n",
                sizeof(sketch::oscillator<float, 2>), sizeof(sketch::oscillator<float, 2>::state),
                sizeof(sketch::oscillator<float, 2, control::frequency | control::sync>),
                sizeof(sketch::oscillator<float, 2, control::frequency | control::sync>::state), sizeof(sketch::oscillator_design<float>),
                sizeof(sketch::phasor<float>), sizeof(sketch::phasor<float>::state), sizeof(sketch::phasor_design));
    std::printf("  double  free %zu and %zu  a frequency control and sync %zu and %zu  the design %zu  a phasor %zu and %zu, its design %zu\n",
                sizeof(sketch::oscillator<double, 2>), sizeof(sketch::oscillator<double, 2>::state),
                sizeof(sketch::oscillator<double, 2, control::frequency | control::sync>),
                sizeof(sketch::oscillator<double, 2, control::frequency | control::sync>::state), sizeof(sketch::oscillator_design<double>),
                sizeof(sketch::phasor<double>), sizeof(sketch::phasor<double>::state), sizeof(sketch::phasor_design));
    std::printf("\n%s\n", g_failures == 0 ? "host_check: every case held" : "host_check: FAILED");
    return g_failures == 0 ? 0 : 1;
}
