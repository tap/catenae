// From the review: the same hole as it stands in the library, a name that is a named stage's whole type.
// The same hole as the library is: a name that is a named stage's whole type.
#include <catenae/catenae.h>
#include "catenae_fixtures/controlled.h"
#include <vector>
#include <cstdio>
using fx_t = catenae_fixtures::swept<2>;
struct n;
using first_t = catenae::named<n, fx_t>;
int main() {
    const auto both = catenae::name<n>(fx_t{}) | catenae::name<first_t>(fx_t{});
    catenae::memory_of<decltype(both)> memory{};
    both.reset(memory.state);
    std::vector<float> sound(16, 1.0f), level(8, 2.0f);
    const std::size_t n_out = both.process(memory, sound, sound, catenae::control<first_t, catenae::unit::level>(level));
    for (float x : sound) std::printf("%g ", static_cast<double>(x));
    std::printf("\n%zu\n", n_out);
    return 0;
}
