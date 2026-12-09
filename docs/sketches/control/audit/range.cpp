// The lead's check of 6.5's count over a range: a q31 low-pass of Q 93 whose range is 0.2 to 0.26
// of the rate. What the library's make() says at the two ends and at a quarter of the rate; then
// the sketch's controlled stage over the design made at 0.2, its control held at a quarter of the
// rate, on the worst input of each state there.
#include "catenae/catenae.h"
#include "control_sketch_as_audited.h"
#include <cmath>
#include <cstdio>
#include <vector>
int main() {
    using S      = catenae::q31;
    using filter = sketch::controlled<S, 1, 1>;
    const float q = 93.0f;
    for (const float f : {0.2f, 0.25f, 0.26f}) {
        std::printf("  q31 low-pass, Q 93, at %.2f of the rate: make() %s\n", static_cast<double>(f),
                    catenae::svf_design<S, 1>::make(catenae::svf_spec<S>{}.with_frequency(f).with_q(q)) ? "accepts" : "refuses");
    }
    const auto made = catenae::svf_design<S, 1>::make(catenae::svf_spec<S>{}.with_frequency(0.2f).with_q(q));
    if (!made) {
        return 1;
    }
    const filter         f{made->rows(), 429497, 2104533975};
    const std::int32_t   quarter = 1 << 30; // c = 0.5
    const std::size_t    frames  = 120000, memory = 8000;
    const double         g = 1.0, k = 1.0 / static_cast<double>(q), a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1;
    for (int which = 0; which < 2; ++which) {
        // The state's response to an impulse, in double, and the input that lines its signs up.
        std::vector<double> h(memory);
        double              ic1 = 0.0, ic2 = 0.0;
        for (std::size_t n = 0; n < memory; ++n) {
            const double v1 = a1 * ic1 + a2 * ((n == 0 ? 1.0 : 0.0) - ic2);
            const double v2 = ic2 + g * v1;
            ic1             = 2.0 * v1 - ic1;
            ic2             = 2.0 * v2 - ic2;
            h[n]            = which == 0 ? ic1 : ic2;
        }
        double sum = 0.0;
        for (const double v : h) {
            sum += std::fabs(v);
        }
        std::vector<std::int32_t> x(frames), c(frames, quarter), y(frames);
        for (std::size_t n = 0; n < frames; ++n) {
            const std::size_t back = (frames - 1 - n) % memory; // a pattern of period `memory`, in the worst phase at the end
            x[n]                   = h[back] >= 0.0 ? 2147483647 : -2147483647 - 1;
        }
        static filter::state st{};
        f.reset(st);
        const std::int64_t limit = catenae::detail::k_svf_state_limit<std::int64_t>;
        std::size_t        at    = 0;
        double             top   = 0.0;
        for (std::size_t n = 0; n < frames; ++n) {
            f.run<sketch::how::fit>(st, &x[n], &c[n], &y[n], 1);
            const std::int64_t v = st.ic[0][0][static_cast<std::size_t>(which)];
            at += (v >= limit || v <= -limit) ? 1u : 0u;
            top = std::fmax(top, std::fabs(static_cast<double>(v)) / 36028797018963968.0); // 2^55 a full scale
        }
        std::printf("  the control held at a quarter of the rate, the worst input of ic%d (its sum of magnitudes there %.3f): "
                    "the state reaches %.3f full scales and is at its limit in %zu of %zu frames\n",
                    which + 1, sum, top, at, frames);
    }
    return 0;
}
