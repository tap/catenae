// From the review: a stage named by an emit's own type. One control argument would drive both.
// One control argument drives two stages: a name that is the emit's own type.
#include <catenae/catenae.h>
#include "catenae_fixtures/controlled.h"
#include <vector>
#include <cstdio>
using gen_t  = catenae_fixtures::leveled<2>;
using emit_t = catenae::emit<2, gen_t>;
using fx_t   = catenae_fixtures::swept<2>;
int main() {
    const auto both = catenae::emit{gen_t{}} | catenae::name<emit_t>(fx_t{});
    catenae::memory_of<decltype(both)> memory{};
    both.reset(memory.state);
    std::vector<float> sound(16, 0.0f), level(8, 2.0f);
    const std::size_t n = both.process(memory, sound, sound, catenae::control<emit_t, catenae::unit::level>(level));
    for (float x : sound) std::printf("%g ", static_cast<double>(x));
    std::printf("\n%zu\n", n);
    return 0;
}
