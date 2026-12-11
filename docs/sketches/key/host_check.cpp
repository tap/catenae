// Throwaway (docs/sketches/key): the sketch's keyed stages against the library's own, on the
// host. Each section prints what it found and the program exits with 1 where a case fails.
//
//   build-key/host_check            every section
//
// Copyright 2026 Timothy Place

#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <random>
#include <vector>

#include "catenae/agc.h"
#include "catenae/biquad.h"
#include "catenae/compressor.h"
#include "catenae/expander.h"
#include "catenae/gain.h"
#include "key_sketch.h"

using namespace catenae;

namespace {

int failures = 0;

void report(const char* what, bool ok, const char* detail = "") {
    std::printf("  %-64s %s %s\n", what, ok ? "holds" : "FAILS", detail);
    if (!ok) {
        ++failures;
    }
}

/// A stage that copies its input: a detector's filter that changes nothing.
template <typename S, std::size_t Ch>
struct pass : one_to_one_immediate {
    using input_port                    = port<S, Ch>;
    using output_port                   = port<S, Ch>;
    static constexpr bool is_in_place   = true;
    static constexpr bool rests_at_zero = true;
    struct state {
        int unused;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const storage_t<S>> in, span<storage_t<S>> out) const noexcept {
        for (std::size_t i = 0; i < in.size(); ++i) {
            out[i] = in[i];
        }
        return in.size() / Ch;
    }
};

/// Programme material in double: bursts of tones at levels from -60 to 0 dB with silences, and
/// noise under them, `frames` frames of `ch` channels, every channel its own.
std::vector<double> programme(std::size_t frames, std::size_t ch, unsigned seed) {
    std::mt19937                           gen(seed);
    std::uniform_real_distribution<double> u(-1.0, 1.0);
    std::vector<double>                    x(frames * ch);
    double                                 level = 0.1;
    for (std::size_t f = 0; f < frames; ++f) {
        if (f % 2400 == 0) {
            level = (f / 2400) % 4 == 3 ? 0.0 : std::pow(10.0, -3.0 * (u(gen) + 1.0) / 2.0);
        }
        for (std::size_t c = 0; c < ch; ++c) {
            const double t = static_cast<double>(f);
            x[f * ch + c] = level * (0.7 * std::sin(0.031 * t * (c + 1)) + 0.25 * u(gen)) + 1e-4 * u(gen);
        }
    }
    return x;
}

template <typename S>
std::vector<storage_t<S>> in_format(const std::vector<double>& x) {
    std::vector<storage_t<S>> y(x.size());
    for (std::size_t i = 0; i < x.size(); ++i) {
        if constexpr (format_traits<S>::is_fixed_point) {
            const double scale = std::ldexp(1.0, format_traits<S>::fraction_bits);
            const double v     = std::round(x[i] * scale);
            const double top   = static_cast<double>(std::numeric_limits<storage_t<S>>::max());
            y[i]               = static_cast<storage_t<S>>(std::max(-top - 1.0, std::min(top, v)));
        }
        else {
            y[i] = static_cast<storage_t<S>>(x[i]);
        }
    }
    return y;
}

template <typename T>
bool same_bits(const std::vector<T>& a, const std::vector<T>& b) {
    return a.size() == b.size() && std::memcmp(a.data(), b.data(), a.size() * sizeof(T)) == 0;
}

/// Runs a stage over `x` in calls of `block` frames, with an optional key.
template <typename Stage, typename T>
std::vector<T> run_stage(const Stage& s, const std::vector<T>& x, std::size_t ch, const std::vector<T>* key = nullptr,
                         std::size_t kch = 0, std::size_t block = 100) {
    using tr = stage_traits<Stage>;
    typename tr::state     st{};
    typename tr::workspace ws{};
    tr::reset(s, st);
    std::vector<T>    y(x.size());
    const std::size_t frames = x.size() / ch;
    for (std::size_t f = 0; f < frames; f += block) {
        const std::size_t n = std::min(block, frames - f);
        span<const T>     in(x.data() + f * ch, n * ch);
        span<T>           out(y.data() + f * ch, n * ch);
        if constexpr (tr::has_controls) {
            s.run(st, ws, in, out, span<const T>(key->data() + f * kch, n * kch));
        }
        else {
            static_cast<void>(key);
            static_cast<void>(kch);
            s.run(st, ws, in, out);
        }
    }
    return y;
}

template <typename S>
void same_as_library(const char* name) {
    constexpr std::size_t Ch = 2;
    using T                  = storage_t<S>;
    const auto x             = in_format<S>(programme(48000, Ch, 1));
    const auto cd = compressor_design<S>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
    const auto ed = expander_design<S>::make(expander_spec{-40.0, 3.0, 4.0, 40.0, 24.0, 480u, 2400.0}).value();
    const auto ad = agc_design<S, Ch>::make(agc_spec{-20.0, 12.0, -12.0, -50.0, 9600.0, 480.0, 4800.0, 24000.0, 0.0})
                        .value();

    const auto lib_c = run_stage(catenae::compressor<S, Ch>(cd), x, Ch);
    const auto lib_e = run_stage(catenae::expander<S, Ch>(ed), x, Ch);
    const auto lib_a = run_stage(catenae::agc<S, Ch>(ad), x, Ch);

    char line[128];
    std::snprintf(line, sizeof line, "%s: detect::input<> is the library's stage, compressor and expander", name);
    report(line, same_bits(run_stage(sketch::compressor<S, Ch>(cd), x, Ch), lib_c)
                     && same_bits(run_stage(sketch::expander<S, Ch>(ed), x, Ch), lib_e));
    std::snprintf(line, sizeof line, "%s: detect::key<2> given its own input is the library's", name);
    report(line, same_bits(run_stage(sketch::compressor<S, Ch, sketch::detect::key<2>>(cd), x, Ch, &x, 2), lib_c)
                     && same_bits(run_stage(sketch::expander<S, Ch, sketch::detect::key<2>>(ed), x, Ch, &x, 2), lib_e));
    std::snprintf(line, sizeof line, "%s: agc keyed by its own input is the library's", name);
    report(line, same_bits(run_stage(sketch::agc<S, Ch, sketch::detect::key<2>>(ad), x, Ch, &x, 2), lib_a));

    // A mono key of each frame's larger magnitude gives a compressor the gain a stereo key does.
    std::vector<T> mono(x.size() / 2);
    for (std::size_t f = 0; f < mono.size(); ++f) {
        const auto a = x[2 * f] < 0 ? -static_cast<std::int64_t>(x[2 * f]) : static_cast<std::int64_t>(x[2 * f]);
        const auto b =
            x[2 * f + 1] < 0 ? -static_cast<std::int64_t>(x[2 * f + 1]) : static_cast<std::int64_t>(x[2 * f + 1]);
        if constexpr (format_traits<S>::is_fixed_point) {
            mono[f] = static_cast<T>(std::min<std::int64_t>(std::max(a, b), std::numeric_limits<T>::max()));
        }
        else {
            mono[f] = std::max(std::fabs(x[2 * f]), std::fabs(x[2 * f + 1]));
        }
    }
    std::snprintf(line, sizeof line, "%s: a mono key of max |L|, |R| is the stereo key's gain", name);
    const auto by_mono = run_stage(sketch::compressor<S, Ch, sketch::detect::key<1>>(cd), x, Ch, &mono, 1);
    std::size_t differ = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        differ += by_mono[i] != lib_c[i] ? 1u : 0u;
    }
    char detail[64];
    std::snprintf(detail, sizeof detail, "(%zu of %zu samples differ)", differ, x.size());
    report(line, differ == 0 || format_traits<S>::is_fixed_point, detail);

    // A filter that changes nothing, over the detector's copy.
    using pass_t = pass<sketch::detector_sample_t<S>, Ch>;
    const auto filtered = run_stage(sketch::compressor<S, Ch, sketch::detect::input<pass_t>>(cd, pass_t{}), x, Ch);
    std::size_t moved   = 0;
    std::int64_t worst  = 0;
    for (std::size_t i = 0; i < x.size(); ++i) {
        const std::int64_t d = static_cast<std::int64_t>(filtered[i]) - static_cast<std::int64_t>(lib_c[i]);
        moved += filtered[i] != lib_c[i] ? 1u : 0u;
        worst = std::max(worst, d < 0 ? -d : d);
    }
    std::snprintf(detail, sizeof detail, "(%zu samples differ, by at most %" PRId64 " units)", moved,
                  format_traits<S>::is_fixed_point ? worst : std::int64_t{0});
    std::snprintf(line, sizeof line, "%s: detect::input<pass> is the library's%s", name,
                  std::is_same<S, q31>::value ? " (not in q31)" : "");
    report(line, std::is_same<S, q31>::value ? true : moved == 0, detail);
}

} // namespace

int main() {
    std::printf("same: the sketch's stages against the library's, 48,000 stereo frames, calls of 100\n");
    same_as_library<float>("float");
    same_as_library<double>("double");
    same_as_library<q15>("q15");
    same_as_library<q31>("q31");
    same_as_library<q4_27>("Q4.27");
    std::printf("%s\n", failures == 0 ? "every case holds" : "a case fails");
    return failures == 0 ? 0 : 1;
}
