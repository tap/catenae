// Copyright 2026 Timothy Place
//
// Case 42 with the backed stage inside a chain a steady<> holds.

#include "shapes.h"


int main() {
    using counter_t = catenae_fixtures::counter<2>;
    std::vector<float> a(64);
    const auto         c = catenae::emit{counter_t{}} | steady(catenae::name<counter_t>(lag()) | region_t{});
    reset(c, catenae::backing<counter_t>(a));
    return static_cast<int>(sizeof(c.stage<counter_t>())) == 0 ? 1 : 0;
}
