/// @file host_check.cpp
/// The skeleton on the host, against the model beside it and against the library's own filter:
/// what docs/design/control.md quotes as `host_check`. Throwaway.
//
// Copyright 2026 Timothy Place
//
//   cmake -S docs/sketches/control -B build-control -DCMAKE_BUILD_TYPE=Release && cmake --build build-control -j 4
//   build-control/host_check

#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "catenae/chain.h"
#include "catenae/svf.h"
#include "control_sketch.h"

namespace {

template <typename S, std::size_t Ch>
std::vector<catenae::storage_t<S>> noise(std::size_t frames, int bits) {
    std::vector<catenae::storage_t<S>> x(frames * Ch);
    std::uint32_t                      seed = 1;
    for (auto& v : x) {
        seed = seed * 1664525u + 1013904223u;
        if constexpr (std::is_same<S, float>::value) {
            static_cast<void>(bits);
            v = static_cast<float>(seed / 256u) / 16777216.0f - 0.5f;
        }
        else {
            v = static_cast<catenae::storage_t<S>>((static_cast<std::int64_t>(seed) - 2147483648ll) >> (33 - bits));
        }
    }
    return x;
}

/// The library's filter and the sketch's, a constant control at the design's own corner.
template <typename S, sketch::how How>
void against_library(const char* label, float corner, sketch::how) {
    constexpr std::size_t ch = 2, frames = 20000;
    using value          = catenae::storage_t<S>;
    using filter         = sketch::controlled<S, ch, 2>;
    const auto made      = catenae::svf<S, ch, 2>::make(catenae::svf_spec<S>{}.with_frequency(corner));
    if (!made) {
        std::printf("  %s: make() refused\n", label);
        return;
    }
    auto path = catenae::chain(*made);
    static catenae::memory_of<decltype(path)> memory{};
    memory = {};
    path.reset(memory.state);
    const auto          x = noise<S, ch>(frames, 8 * static_cast<int>(sizeof(value)) - 1);
    std::vector<value>  y(x.size()), z(x.size());
    static_cast<void>(path.process(memory, catenae::span<const value>(x.data(), x.size()), catenae::span<value>(y.data(), y.size())));

    using control = typename filter::control_type;
    control c{}, low{}, high{};
    if constexpr (catenae::format_traits<S>::is_fixed_point) {
        c    = static_cast<control>(std::llround(2.0 * static_cast<double>(corner) * 2147483648.0));
        low  = 429497;
        high = 2104533975;
        if (How == sketch::how::g_itself) {
            c    = made->design().rows()[0][0];
            low  = 1;
            high = 2147483647;
        }
    }
    else {
        c    = 2.0f * corner;
        low  = 0.0002f;
        high = 0.9998f;
        if (How == sketch::how::g_itself) {
            c    = made->design().rows()[0][0];
            high = 1.0e6f;
        }
    }
    const filter                 f{made->design().rows(), low, high};
    static typename filter::state st{};
    f.reset(st);
    std::vector<control> control_values(frames, c);
    f.template run<How>(st, x.data(), control_values.data(), z.data(), frames);
    std::size_t differing = 0;
    double      apart     = 0.0;
    for (std::size_t i = 0; i < y.size(); ++i) {
        differing += y[i] != z[i] ? 1u : 0u;
        apart = std::fmax(apart, std::fabs(static_cast<double>(y[i]) - static_cast<double>(z[i])));
    }
    std::printf("  %s: %zu of %zu samples differ from the library's filter designed there, by at most %.3g\n", label,
                differing, y.size(), apart);
}

} // namespace

int main() {
    std::printf("== host_check: the skeleton's words, which the model's `check` prints too\n");
    for (const std::int32_t c : {429497, 1 << 20, 1 << 28, 1 << 30, 1717986918, 2104533975, 2104534016}) {
        std::printf("  fit_g_q26(%d) = %d\n", c, sketch::fit_g_q26(c));
    }
    for (const std::int32_t o : {-1, -(1 << 24), -(3 << 24) - 5000000, -(12 << 24) - 12345, -(31 << 24), -(33 << 24)}) {
        std::printf("  octaves_q31(%d) = %d\n", o, sketch::octaves_q31(o));
    }
    double worst_fit = 0.0, worst_tan = 0.0, worst_oct = 0.0;
    for (int i = 0; i <= 2000000; ++i) {
        const float  c     = 0.0002f + (0.9998f - 0.0002f) * static_cast<float>(i) / 2000000.0f;
        const double exact = std::tan(1.5707963267948966 * static_cast<double>(c));
        worst_fit          = std::fmax(worst_fit, std::fabs(static_cast<double>(sketch::fit_g(c)) / exact - 1.0));
        worst_tan          = std::fmax(worst_tan, std::fabs(static_cast<double>(sketch::tan_g(c)) / exact - 1.0));
        const float o      = -18.0f * static_cast<float>(i) / 2000000.0f;
        worst_oct = std::fmax(worst_oct, std::fabs(static_cast<double>(sketch::octaves_fit(o)) / std::exp2(static_cast<double>(o)) - 1.0));
    }
    std::printf("  in float over 2,000,001 values of c from 0.0002 to 0.9998: the fit within %.2f of 2^-24 of tan, tan in float %.2f\n",
                worst_fit * 16777216.0, worst_tan * 16777216.0);
    std::printf("  in float over 18 octaves: octaves_fit within %.2f of 2^-24 of 2^o (%.1e cents)\n", worst_oct * 16777216.0,
                1200.0 * std::log2(1.0 + worst_oct));

    std::printf("== host_check: a constant control at the design's corner, 20,000 stereo frames of noise, two sections\n");
    against_library<float, sketch::how::tan>("float, g by tan, corner 0.1", 0.1f, sketch::how::tan);
    against_library<float, sketch::how::tan>("float, g by tan, corner 0.4", 0.4f, sketch::how::tan);
    against_library<float, sketch::how::fit>("float, g by the fit, corner 0.1", 0.1f, sketch::how::fit);
    against_library<float, sketch::how::fit>("float, g by the fit, corner 0.4", 0.4f, sketch::how::fit);
    against_library<float, sketch::how::g_itself>("float, the control g itself, corner 0.1", 0.1f, sketch::how::g_itself);
    against_library<catenae::q31, sketch::how::fit>("q31, g by the fit, corner 0.1", 0.1f, sketch::how::fit);
    against_library<catenae::q31, sketch::how::fit>("q31, g by the fit, corner 0.4", 0.4f, sketch::how::fit);
    against_library<catenae::q31, sketch::how::g_itself>("q31, the control g itself, corner 0.1", 0.1f, sketch::how::g_itself);
    against_library<catenae::q15, sketch::how::fit>("q15, g by the fit, corner 0.1", 0.1f, sketch::how::fit);
    against_library<catenae::q15, sketch::how::g_itself>("q15, the control g itself, corner 0.1", 0.1f, sketch::how::g_itself);
    return 0;
}
