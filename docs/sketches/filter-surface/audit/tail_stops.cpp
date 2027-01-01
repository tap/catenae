// Copyright 2026 Timothy Place
//
// tail_stops.cpp: a rows designer returns, and what it returns can stop the program one call later. Rows the
// designers make whose exact tail is SIZE_MAX, then a chain of such a design and a plain one asked for its tail:
// the chain sums tails under check_always. `tail_stops` runs the biquad's, `tail_stops svf` the svf's; each
// prints the design and then asks the chain, and the process's status is the handler's trap (132) where it stops.
// Then the latency a float svf rows designer states against the scale of the mixes, which no delay depends on.
#include <cfloat>
#include <limits>

#include "catenae/chain.h"
#include "rows_support.h"

int main(int argc, char**) {
    if (argc == 1) {
        for (int k : {1, 2, 16, 4096}) {
            double a2 = 1.0;
            for (int i = 0; i < k; ++i) a2 = std::nextafter(a2, 0.0);
            const auto d = biquad_design<double, 1>::from_spec(biquad_rows<1>{{{{1, 0, 0, -1.2, a2}}}, 0.0, latency_band::everywhere});
            if (!d) {
                std::printf("biquad rows, a2 %d double steps under 1: %s\n", k, said(d));
                continue;
            }
            std::printf("biquad rows, a2 %d double steps under 1: made, latency %g +- %g, tails %zu and %zu%s\n", k,
                        static_cast<double>(d->latency().nominal), static_cast<double>(d->latency().deviation), d->tail_frames(),
                        d->practical_tail_frames(), d->tail_frames() == std::numeric_limits<std::size_t>::max() ? " (SIZE_MAX)" : "");
        }
        double a2 = std::nextafter(1.0, 0.0);
        const auto made  = biquad_design<double, 1>::from_spec(biquad_rows<1>{{{{1, 0, 0, -1.2, a2}}}, 0.0, latency_band::everywhere});
        const auto plain = biquad_design<double, 1>::from_spec(biquad_spec{}.with_frequency(0.01));
        if (!made || !plain) return 1;
        const auto both = biquad<double, 1, 1>{*made} | biquad<double, 1, 1>{*plain};
        std::printf("the chain of that design and a plain low-pass, asked for its tail:\n");
        std::fflush(stdout);
        std::printf("  %zu\n", both.tail_frames());
        return 0;
    }
    using row = std::array<float, 5>;
    for (float m : {1.0f, 1e-20f, 1e-22f, 1e20f, 1e25f, 1e30f}) {
        const auto d = svf_design<float, 2>::from_spec(svf_rows<float, 2>{{{row{0.1f, 1.414f, m, m, m}, row{0.1f, 1.414f, 1 / m, 1 / m, 1 / m}}}, 0.0f, latency_band::everywhere, 0});
        if (!d)
            std::printf("svf rows, mixes m and 1/m in two rows, m %g: %s\n", static_cast<double>(m), said(d));
        else
            std::printf("svf rows, mixes m and 1/m in two rows, m %g: made, latency %g +- %g, tails %zu and %zu\n", static_cast<double>(m),
                        static_cast<double>(d->latency().nominal), static_cast<double>(d->latency().deviation), d->tail_frames(), d->practical_tail_frames());
    }
    for (float m : {1.0f, 1e19f, 1e25f}) {
        const auto d = svf_design<float, 2>::from_spec(svf_rows<float, 2>{{{row{0.1f, 0.1f, 0, m, 0}, row{0.1f, 0.1f, 0, 1 / m, 0}}}, 0.1f / 3.14159265f, latency_band::everywhere, 0});
        if (!d) {
            std::printf("svf rows, band-pass mixes m and 1/m, m %g: %s\n", static_cast<double>(m), said(d));
            continue;
        }
        std::printf("svf rows, band-pass mixes m and 1/m, m %g: made, latency %g +- %g, tails %zu and %zu\n", static_cast<double>(m),
                    static_cast<double>(d->latency().nominal), static_cast<double>(d->latency().deviation), d->tail_frames(), d->practical_tail_frames());
        if (d->tail_frames() == std::numeric_limits<std::size_t>::max()) {
            const auto plain = svf_design<float, 2>::from_spec(svf_spec<float>{});
            if (!plain) return 1;
            const auto both = svf<float, 1, 2>{*d} | svf<float, 1, 2>{*plain};
            std::printf("the chain of that design and a default one, asked for its tail:\n");
            std::fflush(stdout);
            std::printf("  %zu\n", both.tail_frames());
        }
    }
}
