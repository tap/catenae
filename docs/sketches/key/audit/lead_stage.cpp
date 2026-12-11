// Throwaway (docs/sketches/key/audit): the lead's checks of the stage findings of the audit of
// 2026-12-11 (docs/audits/2026-12-11-key-design.md). Built against a checkout with key.patch
// applied, as host_check is:
//
//   g++ -std=c++17 -O2 -ffp-contract=off -fno-exceptions -fno-rtti -I docs/sketches/key \
//       -I build-key/catenae/generated/include -I $KEYPROTO/include \
//       docs/sketches/key/audit/lead_stage.cpp \
//       build-key/catenae/CMakeFiles/catenae_trap_handler.dir/src/handler/trap.cpp.o \
//       build-key/catenae/libcatenae.a -o build-key/lead_stage
//
// Sections: in_place (a filter that is not in place, run over one buffer), held (run_held against
// run with the key repeating its last value), mono (a mono key of each frame's larger magnitude
// at the format's most negative word), agc_sum (a mono key against a stereo key of the same
// programme in the leveler).
//
// Copyright 2026 Timothy Place

#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

#include "catenae/agc.h"
#include "catenae/compressor.h"
#include "key_sketch.h"

using namespace catenae;

namespace {

/// A filter that swaps its two channels, declared not in place: each output frame is written
/// from the input frame, so run over one buffer its second write reads its first.
struct swap2 : one_to_one_immediate {
    using input_port                    = port<float, 2>;
    using output_port                   = port<float, 2>;
    static constexpr bool is_in_place   = false;
    static constexpr bool rests_at_zero = true;
    struct state {
        int unused;
    };
    using workspace = no_workspace;
    std::size_t run(state&, workspace&, span<const float> in, span<float> out) const noexcept {
        for (std::size_t f = 0; f < in.size() / 2; ++f) {
            out[2 * f]     = in[2 * f + 1];
            out[2 * f + 1] = in[2 * f];
        }
        return in.size() / 2;
    }
};

std::vector<float> programme(std::size_t frames, unsigned seed) {
    std::mt19937                          gen(seed);
    std::uniform_real_distribution<float> u(-1.0f, 1.0f);
    std::vector<float>                    x(frames * 2);
    for (std::size_t f = 0; f < frames; ++f) {
        const float env = (f / 4800) % 2 == 0 ? 0.5f : 0.02f;
        x[2 * f]        = env * std::sin(0.031f * static_cast<float>(f));
        x[2 * f + 1]    = env * u(gen);
    }
    return x;
}

const auto cd = compressor_design<float>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();

void in_place() {
    const std::size_t                               n = 48000;
    const auto                                      x = programme(n, 1);
    const compressor<float, 2>                      lib{cd};
    const sketch::compressor<float, 2, sketch::detect::input<swap2>> sk{cd, swap2{}};
    compressor<float, 2>::state                     ls{};
    compressor<float, 2>::workspace                 lw{};
    decltype(sk)::state                             ss{};
    decltype(sk)::workspace                         sw{};
    stage_traits<compressor<float, 2>>::reset(lib, ls);
    stage_traits<std::remove_const_t<decltype(sk)>>::reset(sk, ss);
    std::vector<float> a(x.size()), b(x.size());
    lib.run(ls, lw, span<const float>(x), span<float>(a));
    sk.run(ss, sw, span<const float>(x), span<float>(b));
    std::size_t differ = 0;
    double      worst  = 0.0;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) {
            ++differ;
            if (a[i] != 0.0f && b[i] != 0.0f) {
                worst = std::max(worst, std::fabs(20.0 * std::log10(std::fabs(b[i] / a[i]))));
            }
        }
    }
    std::printf("in_place: a swap of the two channels, declared not in place, as the detector's filter\n"
                "  (each frame's largest magnitude is the swap's, so the library's compressor is the answer)\n"
                "  %zu of %zu samples differ, by up to %.2f dB\n",
                differ, a.size(), worst);
}

void held() {
    const std::size_t                                    n = 4800;
    const auto                                           x = programme(n + 2400, 2);
    std::vector<float>                                   key(n + 2400);
    for (std::size_t f = 0; f < key.size(); ++f) {
        key[f] = 0.5f * std::sin(0.01f * static_cast<float>(f));
    }
    using stage = sketch::compressor<float, 2, sketch::detect::key<1>>;
    const stage     s{cd};
    stage::state     s1{}, s2{};
    stage::workspace w{};
    stage_traits<stage>::reset(s, s1);
    stage_traits<stage>::reset(s, s2);
    std::vector<float> o1(2 * (n + 2400)), o2(2 * (n + 2400));
    // Both run n frames with the key.
    s.run(s1, w, span<const float>(x.data(), 2 * n), span<float>(o1.data(), 2 * n), span<const float>(key.data(), n));
    s.run(s2, w, span<const float>(x.data(), 2 * n), span<float>(o2.data(), 2 * n), span<const float>(key.data(), n));
    // Then 2400 frames: run_held, against run with the key repeating its last value.
    std::vector<float> last(2400, key[n - 1]);
    s.run_held(s1, w, span<const float>(x.data() + 2 * n, 4800), span<float>(o1.data() + 2 * n, 4800));
    s.run(s2, w, span<const float>(x.data() + 2 * n, 4800), span<float>(o2.data() + 2 * n, 4800),
          span<const float>(last));
    std::size_t differ = 0;
    for (std::size_t i = 2 * n; i < o1.size(); ++i) {
        differ += o1[i] != o2[i] ? 1 : 0;
    }
    const double g1 = 20.0 * std::log10(std::fabs(o1.back() / x.back()));
    const double g2 = 20.0 * std::log10(std::fabs(o2.back() / x.back()));
    std::printf("held: a keyed compressor's run_held after 4800 frames, against run with the key repeating\n"
                "  its last value (%.4f), over 2400 frames: %zu of 4800 samples differ; the gain at the end\n"
                "  %.2f dB held, %.2f dB repeating\n",
                static_cast<double>(key[n - 1]), differ, g1, g2);
}

template <typename S>
void mono_at() {
    using st          = storage_t<S>;
    const auto design = compressor_design<S>::make(compressor_spec{-30.0, 4.0, 6.0, 48.0, 4800.0, 3.0}).value();
    const std::size_t n = 24000;
    std::vector<st>   x(2 * n), m(n);
    std::mt19937      gen(3);
    std::uniform_int_distribution<std::int64_t> u(std::numeric_limits<st>::min(), std::numeric_limits<st>::max());
    for (std::size_t f = 0; f < n; ++f) {
        // A clipped programme: one frame in four at the most negative word.
        x[2 * f]     = f % 4 == 0 ? std::numeric_limits<st>::min() : static_cast<st>(u(gen) / 8);
        x[2 * f + 1] = static_cast<st>(u(gen) / 8);
        const std::int64_t a = std::llabs(static_cast<std::int64_t>(x[2 * f]));
        const std::int64_t b = std::llabs(static_cast<std::int64_t>(x[2 * f + 1]));
        const std::int64_t mag = std::max(a, b);
        m[f] = static_cast<st>(std::min<std::int64_t>(mag, std::numeric_limits<st>::max()));
    }
    using two = sketch::compressor<S, 2, sketch::detect::key<2>>;
    using one = sketch::compressor<S, 2, sketch::detect::key<1>>;
    const two s2{design};
    const one s1{design};
    typename two::state t2{};
    typename one::state t1{};
    typename two::workspace w2{};
    typename one::workspace w1{};
    stage_traits<two>::reset(s2, t2);
    stage_traits<one>::reset(s1, t1);
    std::vector<st> o2(2 * n), o1(2 * n);
    s2.run(t2, w2, span<const st>(x), span<st>(o2), span<const st>(x));
    s1.run(t1, w1, span<const st>(x), span<st>(o1), span<const st>(m));
    std::size_t differ = 0;
    for (std::size_t i = 0; i < o1.size(); ++i) {
        differ += o1[i] != o2[i] ? 1 : 0;
    }
    std::printf("  %-6s %zu of %zu samples differ\n", sizeof(st) == 2 ? "q15" : "q31", differ, o1.size());
}

void mono() {
    std::printf("mono: a stereo key against a mono key of each frame's larger magnitude, clamped to the\n"
                "  format, over a programme one frame in four at the most negative word\n");
    mono_at<q15>();
    mono_at<q31>();
}

void agc_sum() {
    const agc_spec spec{-20.0, 12.0, -12.0, -50.0, 9600.0, 480.0, 4800.0, 24000.0, 0.0};
    const auto     d2 = agc_design<float, 2>::make(spec).value();
    const auto     d1 = agc_design<float, 1>::make(spec).value();
    const std::size_t n = 96000;
    std::vector<float> x(2 * n), mono(n);
    for (std::size_t f = 0; f < n; ++f) {
        const float v = 0.0447f * std::sin(0.0571f * static_cast<float>(f));   // -30 dBFS RMS
        mono[f]       = v;
        x[2 * f]      = v;
        x[2 * f + 1]  = v;
    }
    using two = sketch::agc<float, 2, sketch::detect::key<2>>;
    using one = sketch::agc<float, 2, sketch::detect::key<1>>;
    const two s2{d2};
    const one s1{d1};
    typename two::state t2{};
    typename one::state t1{};
    typename two::workspace w2{};
    typename one::workspace w1{};
    stage_traits<two>::reset(s2, t2);
    stage_traits<one>::reset(s1, t1);
    std::vector<float> o2(2 * n), o1(2 * n);
    s2.run(t2, w2, span<const float>(x), span<float>(o2), span<const float>(x));
    s1.run(t1, w1, span<const float>(x), span<float>(o1), span<const float>(mono));
    auto settled = [&](const std::vector<float>& o) {
        double num = 0.0, den = 0.0;
        for (std::size_t i = o.size() - 9600; i < o.size(); ++i) {
            num += static_cast<double>(o[i]) * o[i];
            den += static_cast<double>(x[i]) * x[i];
        }
        return 10.0 * std::log10(num / den);
    };
    std::printf("agc_sum: a programme of two equal channels at -30 dBFS RMS, target -20 dB, weights 1\n"
                "  keyed by both channels, agc_design<float, 2>: settled gain %.3f dB\n"
                "  keyed by one of them, agc_design<float, 1>:   settled gain %.3f dB\n",
                settled(o2), settled(o1));
}

}  // namespace

int main(int argc, char** argv) {
    auto want = [&](const char* name) {
        if (argc < 2) {
            return true;
        }
        for (int i = 1; i < argc; ++i) {
            if (std::string(argv[i]) == name) {
                return true;
            }
        }
        return false;
    };
    if (want("in_place")) {
        in_place();
    }
    if (want("held")) {
        held();
    }
    if (want("mono")) {
        mono();
    }
    if (want("agc_sum")) {
        agc_sum();
    }
    return 0;
}
