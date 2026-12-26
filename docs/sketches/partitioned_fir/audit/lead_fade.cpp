// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/partitioned_fir/audit): the fade's law of section 7.2 against the
// second sketch's own kernel (partitioned_fir_kernel2.cpp, linked as it is), at a hop that is a
// power of two and at D60's. Three ways to read "old + (new - old)(n + 1) / Hop", each rounding
// rounded: the weight (n + 1) / Hop formed first; the product (new - old)(n + 1) divided by Hop;
// and delay_line's form, g = (n + 1)(1 / Hop). And what a fade between two outputs that are both
// a zero of negative sign writes.

#include <cmath>

#include "lead.h"

namespace {

    template <typename T>
    void row(std::size_t hop) {
        lead::noise                      g(hop);
        std::vector<T>                   was(hop);
        std::vector<T>                   to(hop);
        std::vector<catenae::complex<T>> fresh(hop / 2);
        std::size_t                      unlike[3]  = {0, 0, 0};
        std::size_t                      inexact    = 0;
        std::size_t                      other_gain = 0;
        const std::size_t                hops       = 200;
        for (std::size_t n = 0; n < hop; ++n) {
            const T w  = static_cast<T>(n + 1) / static_cast<T>(hop);
            const T g2 = static_cast<T>(n + 1) * (T{1} / static_cast<T>(hop));
            inexact += static_cast<long double>(w) * static_cast<long double>(hop) != static_cast<long double>(n + 1) ? 1u : 0u;
            other_gain += lead::same_bits(w, g2) ? 0u : 1u;
        }
        for (std::size_t h = 0; h < hops; ++h) {
            for (std::size_t n = 0; n < hop; ++n) {
                was[n] = static_cast<T>(g.next());
                to[n]  = was[n];
                const T now = static_cast<T>(g.next());
                if (n % 2 == 0) {
                    fresh[n / 2].re = now;
                }
                else {
                    fresh[n / 2].im = now;
                }
            }
            sketch2::partitioned_fir_fade(to.data(), 1, fresh.data(), hop);
            for (std::size_t n = 0; n < hop; ++n) {
                const T now = n % 2 == 0 ? fresh[n / 2].re : fresh[n / 2].im;
                const T d   = now - was[n];
                const T w   = static_cast<T>(n + 1) / static_cast<T>(hop);
                const T a   = was[n] + d * w;
                const T p   = d * static_cast<T>(n + 1);
                const T b   = was[n] + p / static_cast<T>(hop);
                const T g2  = static_cast<T>(n + 1) * (T{1} / static_cast<T>(hop));
                const T c   = was[n] + d * g2;
                unlike[0] += lead::same_bits(a, to[n]) ? 0u : 1u;
                unlike[1] += lead::same_bits(b, to[n]) ? 0u : 1u;
                unlike[2] += lead::same_bits(c, to[n]) ? 0u : 1u;
            }
        }
        std::printf("%s Hop %4zu: %zu of %zu weights (n + 1) / Hop are not exact, %zu differ from (n + 1)(1 / Hop); of %zu faded "
                    "values the kernel's differ from old + (new - old) w in %zu, from old + ((new - old)(n + 1)) / Hop in %zu, "
                    "from old + (new - old) g, g = (n + 1)(1 / Hop), in %zu\n",
                    sizeof(T) == 4 ? "float " : "double", hop, inexact, hop, other_gain, hops * hop, unlike[0], unlike[1],
                    unlike[2]);
    }

} // namespace


int main() {
    row<float>(64);
    row<float>(256);
    row<float>(480);
    row<float>(960);
    row<double>(480);
    float                        to[4] = {-0.0f, -0.0f, -0.0f, -0.0f};
    const catenae::complex<float> fresh[2] = {{-0.0f, -0.0f}, {-0.0f, -0.0f}};
    sketch2::partitioned_fir_fade(to, 1, fresh, 4);
    std::printf("a fade of 4 frames between two outputs that are each -0: the sign bits written are %d %d %d %d\n",
                static_cast<int>(std::signbit(to[0])), static_cast<int>(std::signbit(to[1])),
                static_cast<int>(std::signbit(to[2])), static_cast<int>(std::signbit(to[3])));
    return 0;
}
