// Copyright 2026 Timothy Place
//
// A control by the name of a steady<> of its stage.

#include "shapes.h"


int main() {
    const auto                      c = catenae::chain(catenae::name<first>(steady(swept_t{})));
    catenae::memory_of<decltype(c)> m{};
    c.reset(m);
    float x[4] = {};
    float g[2] = {};
    return static_cast<int>(
        c.process(m, catenae::span<const float>(x), catenae::span<float>(x),
                  catenae::control<first, catenae::unit::level>(catenae::span<const float>(g))));
}
