// Copyright 2026 Timothy Place
//
// Case 43 by the names of the stages inside, as the library is.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    const auto c = steady(catenae::name<first>(lag())) | steady(catenae::name<first>(swept_t{}));
    catenae::memory_of<decltype(c)> m{};
    c.reset(m, catenae::backing<first>(a));
    float x[4] = {};
    float g[2] = {};
    return static_cast<int>(
        c.process(m, catenae::span<const float>(x), catenae::span<float>(x),
                  catenae::control<first, catenae::unit::level>(catenae::span<const float>(g))));
}
