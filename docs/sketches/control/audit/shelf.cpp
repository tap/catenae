#include "catenae/catenae.h"
#include "control_sketch_as_audited.h"
#include <cmath>
#include <cstdio>
template <typename S>
static bool accepts(catenae::svf_response r, double f, double db) {
    return static_cast<bool>(catenae::svf_design<S, 1>::make(
        catenae::svf_spec<S>{}.with_q(0.7071f).with_response(r).with_frequency(static_cast<float>(f)).with_gain_db(static_cast<float>(db))));
}
template <typename S>
static double edge(catenae::svf_response r, double db, double inside, double outside) {
    for (int i = 0; i < 40; ++i) {
        const double mid = 0.5 * (inside + outside);
        (accepts<S>(r, mid, db) ? inside : outside) = mid;
    }
    return inside;
}
int main() {
    using catenae::svf_response;
    const double factor = std::pow(10.0, 24.0 / 80.0); // sqrt(A), A = 10^(dB/40)
    std::printf("  sqrt(A) at 24 dB: %.6f\n", factor);
    std::printf("  q31, high shelf +24 dB: make() accepts a corner up to %.7f of the rate\n",
                edge<catenae::q31>(svf_response::high_shelf, 24.0, 0.1, 0.4999));
    std::printf("  q31, low shelf +24 dB: make() accepts a corner from %.4e\n",
                edge<catenae::q31>(svf_response::low_shelf, 24.0, 0.1, 1e-5));
    std::printf("  float, high shelf +24 dB: up to %.7f; low shelf +24 dB: from %.4e\n",
                edge<float>(svf_response::high_shelf, 24.0, 0.1, 0.49999), edge<float>(svf_response::low_shelf, 24.0, 0.1, 1e-6));
    const std::int32_t top = sketch::fit_g_q26(2104533975);
    std::printf("  the fit at the clamp's highest word: %d, %.4f; times sqrt(A): %.2f, and Q5.26 ends at 32\n", top,
                top / 67108864.0, top / 67108864.0 * factor);
    std::printf("  q31, a high shelf of +24 dB at 0.1 of the rate: make() %s\n",
                accepts<catenae::q31>(svf_response::high_shelf, 0.1, 24.0) ? "accepts" : "refuses");
    const double g49 = std::tan(3.141592653589793 * 0.49);
    std::printf("  the boost at which g(0.49) times sqrt(A) passes 32: %.3f dB\n", 80.0 * std::log10(32.0 / g49));
    return 0;
}
