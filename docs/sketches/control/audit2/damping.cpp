// The second audit's check of 6.10's figure with no program behind it: how far the damping of a
// float frame's words, 1 - a1 - g a2 as the kernel has it, stands from k a2, over every float g
// between the makers' bounds, and whether the kernel's own test refuses any (CAT-SVF-DESIGN-012).
// Throwaway; audit2_checks.py builds and runs it.
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "catenae/svf_design.h"

int main() {
    namespace cd = catenae::detail;
    const float low = cd::k_svf_g_low<float>, high = cd::k_svf_g_high<float>;
    std::uint32_t first, last;
    std::memcpy(&first, &low, 4);
    std::memcpy(&last, &high, 4);
    for (const float k : {0.01f, 0.02f, 0.1f, 2.0f}) {
        double least = 0.0, most = 0.0;
        float  at_least = 0.0f, at_most = 0.0f;
        long   refused = 0;
        for (std::uint32_t bits = first; bits <= last; ++bits) {
            float g;
            std::memcpy(&g, &bits, 4);
            const auto   pair = cd::svf_derived(g, k);
            const double off  = static_cast<double>(cd::svf_half_damping(g, pair[0], pair[1]))
                                / (static_cast<double>(k) * static_cast<double>(pair[1])) - 1.0;
            if (off < least) {
                least    = off;
                at_least = g;
            }
            if (off > most) {
                most    = off;
                at_most = g;
            }
            refused += cd::svf_damped(g, k, pair[0], pair[1]) ? 0 : 1;
        }
        std::printf("  k %-5g %u floats of g, %.6g to %.6g: the damping against k a2 from %+.3f %% (g %.9g) to %+.3f %% (g %.9g); "
                    "the kernel's test refuses %ld\n",
                    static_cast<double>(k), last - first + 1, static_cast<double>(low), static_cast<double>(high), 100.0 * least,
                    static_cast<double>(at_least), 100.0 * most, static_cast<double>(at_most), refused);
    }
    return 0;
}
