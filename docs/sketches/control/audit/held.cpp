// The lead's check of 6.8's Limit: the library's svf, designed at a corner, against the sketch's
// controlled stage with a control held at that corner, g by the fit. One low-pass section, a sine
// at the corner whose output peaks near 0.9 of full scale.
#include "catenae/catenae.h"
#include "control_sketch_as_audited.h"
#include <cmath>
#include <cstdio>
#include <vector>
template <typename S>
static void one(const char* format, double corner, double q) {
    using value   = catenae::storage_t<S>;
    using filter  = sketch::controlled<S, 1, 1>;
    using control = typename filter::control_type;
    constexpr bool fixed = catenae::format_traits<S>::is_fixed_point;
    const auto made = catenae::svf<S, 1, 1>::make(
        catenae::svf_spec<S>{}.with_frequency(static_cast<float>(corner)).with_q(static_cast<float>(q)));
    if (!made) {
        std::printf("  %-5s corner %-7g Q %-6g make() refused\n", format, corner, q);
        return;
    }
    const std::size_t  frames = static_cast<std::size_t>(std::fmin(400000.0, std::fmax(20000.0, 40.0 * q / corner)));
    const double       full   = fixed ? std::ldexp(1.0, 8 * static_cast<int>(sizeof(value)) - 1) : 1.0;
    std::vector<value> x(frames), y(frames), z(frames);
    for (std::size_t i = 0; i < frames; ++i) {
        const double v = 0.9 / std::fmax(q, 1.0) * std::sin(6.283185307179586 * corner * static_cast<double>(i));
        x[i]           = fixed ? static_cast<value>(std::llround(v * full)) : static_cast<value>(v);
    }
    auto path = catenae::chain(*made);
    static catenae::memory_of<decltype(path)> memory{};
    memory = {};
    path.reset(memory.state);
    static_cast<void>(path.process(memory, catenae::span<const value>(x.data(), frames), catenae::span<value>(y.data(), frames)));
    control c{}, low{}, high{};
    if (fixed) {
        c    = static_cast<control>(std::llround(2.0 * static_cast<double>(static_cast<float>(corner)) * 2147483648.0));
        low  = 429497;
        high = 2104533975;
    }
    else {
        c    = static_cast<control>(2.0f * static_cast<float>(corner));
        low  = static_cast<control>(0.0002f);
        high = static_cast<control>(0.9998f);
    }
    const filter                  f{made->design().rows(), low, high};
    static typename filter::state st{};
    f.reset(st);
    std::vector<control> held(frames, c);
    f.template run<sketch::how::fit>(st, x.data(), held.data(), z.data(), frames);
    double apart = 0.0, peak = 0.0;
    for (std::size_t i = 0; i < frames; ++i) {
        apart = std::fmax(apart, std::fabs(static_cast<double>(y[i]) - static_cast<double>(z[i])));
        peak  = std::fmax(peak, std::fabs(static_cast<double>(y[i])));
    }
    const double designed = static_cast<double>(made->design().rows()[0][0]);
    const double fitted   = static_cast<double>(f.template g_of<sketch::how::fit>(c));
    std::printf("  %-5s corner %-7g Q %-6g g designed %.9g, fitted %.9g; output peak %.3f of full scale; ", format, corner, q,
                designed, fitted, peak / full);
    if (apart > 0.0) {
        std::printf("apart by at most %.4g (%.1f dB under the peak)\n", apart, 20.0 * std::log10(apart / peak));
    }
    else {
        std::printf("the same output\n");
    }
}
int main() {
    for (const double corner : {1e-4, 0.01, 0.1, 0.4}) {
        for (const double q : {0.7071, 10.0, 100.0}) {
            one<catenae::q31>("q31", corner, q);
        }
    }
    for (const double corner : {1e-4, 0.01, 0.1, 0.4, 0.4998}) {
        for (const double q : {0.7071, 100.0}) {
            one<float>("float", corner, q);
        }
    }
    one<catenae::q15>("q15", 1e-4, 30.0);
    one<catenae::q15>("q15", 0.1, 0.7071);
    return 0;
}
