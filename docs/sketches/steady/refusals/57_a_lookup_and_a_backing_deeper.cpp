// Copyright 2026 Timothy Place
//
// Case 41 with the backed stage inside a chain the first steady<> holds.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    const auto         c = steady(catenae::name<gain_t>(lag()) | region_t{}) | steady(k_gain);
    reset(c, catenae::backing<gain_t>(a));
    return static_cast<const void*>(&c.stage<gain_t>()) == static_cast<const void*>(&c.stage<1>()) ? 0 : 1;
}
