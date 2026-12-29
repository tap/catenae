/// @file bands.cpp
/// @brief Link what makes a `float` band list at run time, and nothing else.
//
// Copyright 2026 Timothy Place
//
// Every function of catenae/bands.h, in float, over numbers the compiler does not see: each maker, a
// Q set, a list taken to a host's rate, its edges and its crossovers. An image of it holds software
// double only if one of them does a double's arithmetic, which CAT-BANDS-012 says none does.

#include "catenae/bands.h"

#include <array>
#include <cstddef>

namespace {

    /// What a host turns: two ends, a rate and a Q.
    struct knobs {
        float    low;
        float    high;
        unsigned rate;
        float    q;
    };

    /// The sum of a list's edges and crossovers at a rate; 0 where it was refused.
    template <std::size_t N>
    float read(const catenae::expected<catenae::bands<float, N>, catenae::status>& made, const knobs& k) noexcept {
        if (!made.has_value()) {
            return 0.0f;
        }
        const auto here = catenae::at_rate<float>(made->with_q(k.q).with_q(0, k.low), k.rate);
        if (!here.has_value()) {
            return 0.0f;
        }
        float sum = here->q[0];
        for (const float edge : catenae::band_edges(*here)) {
            sum += edge;
        }
        for (const float crossover : catenae::crossover_frequencies(*here)) {
            sum += crossover;
        }
        return sum;
    }

    float lists(const knobs& k) noexcept {
        const std::array<float, 3> centres = {k.low, k.low + k.q, k.high};
        const std::array<float, 3> qs      = {k.q, k.q, k.q};
        return read(catenae::standard_bands<10>(k.low, k.high), k) + read(catenae::spaced_bands<31>(k.low, k.high), k)
               + read(catenae::explicit_bands(centres), k) + read(catenae::explicit_bands(centres, qs), k);
    }

} // namespace


int main() {
    // Keep the makers reachable through link-time garbage collection even on bare metal.
    auto* volatile made = &lists;
    return made == nullptr ? 1 : 0;
}
