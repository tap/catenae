// From the review: an emit beside a controlled stage named by its generator's type.
#include <catenae/catenae.h>
#include "catenae_fixtures/controlled.h"
#include <vector>
using gen_t = catenae_fixtures::leveled<2>;
using fx_t  = catenae_fixtures::swept<2>;
int main() {
    const auto c = catenae::emit{gen_t{}} | catenae::name<gen_t>(fx_t{});
    catenae::memory_of<decltype(c)> memory{};
    c.reset(memory.state);
    std::vector<float> sound(16), a(8, 1.0f), b(8, 1.0f);
    return static_cast<int>(c.process(memory, sound, sound, catenae::control<gen_t, catenae::unit::level>(a),
                                      catenae::control<catenae::emit<2, gen_t>, catenae::unit::level>(b)));
}
