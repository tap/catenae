// The lead's check of 6.7's latency over a range: the library's own designs at a range's two ends
// and between them.
#include "catenae/catenae.h"
#include <cmath>
#include <cstdio>
static void row(catenae::svf_response r, const char* name, float q, float low, float high) {
    const auto at = [&](float f) {
        return catenae::svf_design<float, 1>::make(catenae::svf_spec<float>{}.with_response(r).with_frequency(f).with_q(q))
            ->latency();
    };
    const catenae::stage_latency a = at(low), b = at(high);
    // 6.7: the nominal at the design's own corner (here the lower end), its deviation widened to cover the two ends.
    const double nominal = static_cast<double>(a.nominal);
    const double widened = std::fmax(static_cast<double>(a.deviation),
                                     std::fabs(static_cast<double>(b.nominal) - nominal) + static_cast<double>(b.deviation));
    double needed = 0.0, where = 0.0;
    for (int i = 0; i <= 2000; ++i) {
        const float                  f = low * std::pow(high / low, static_cast<float>(i) / 2000.0f);
        const catenae::stage_latency l = at(f);
        const double need = std::fabs(static_cast<double>(l.nominal) - nominal) + static_cast<double>(l.deviation);
        if (need > needed) {
            needed = need;
            where  = static_cast<double>(f);
        }
    }
    std::printf("  %-9s Q %-4g %.2f to %.2f: at the ends %.3f +- %.3f and %.3f +- %.3f; widened to the ends %.3f; "
                "needed %.3f at %.4f (%.2f times)\n",
                name, static_cast<double>(q), static_cast<double>(low), static_cast<double>(high),
                static_cast<double>(a.nominal), static_cast<double>(a.deviation), static_cast<double>(b.nominal),
                static_cast<double>(b.deviation), widened, needed, where, needed / widened);
}
int main() {
    row(catenae::svf_response::bandpass, "band-pass", 10.0f, 0.1f, 0.4f);
    row(catenae::svf_response::bandpass, "band-pass", 50.0f, 0.1f, 0.4f);
    row(catenae::svf_response::bandpass, "band-pass", 10.0f, 0.05f, 0.45f);
    row(catenae::svf_response::lowpass, "low-pass", 10.0f, 0.1f, 0.4f);
    row(catenae::svf_response::notch, "notch", 10.0f, 0.1f, 0.4f);
    return 0;
}
