// Copyright 2026 Timothy Place
//
// Throwaway (docs/sketches/multiband/crossover). A table in a constant expression whose corner is one
// `float` above the highest a crossover takes.
//
// Expect: (constant expression|check_failed_then_trap|constexpr variable '?rom'? must be initialized)

#include "sketch/crossover.h"

namespace {

#ifdef SKETCH_CF_CONTROL
    constexpr float k_corner = sketch::crossover_max_frequency<float>;
#else
    constexpr float k_corner = sketch::crossover_max_frequency<float> + 2.9802322387695312e-8F;
    static_assert(k_corner > sketch::crossover_max_frequency<float>, "the next float above it");
#endif

    using design = sketch::crossover_design<float, 2>;

    constexpr design rom = design::from_table({{sketch::g_fit(k_corner)}}, catenae::svf_numbers{});

} // namespace

int main() {
    return rom.g()[0] > 0.0F ? 0 : 1;
}
