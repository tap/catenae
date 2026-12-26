// Copyright 2026 Timothy Place
//
// One type, two stages: backing<gain_t> binds the first, stage<gain_t>() is the second.

#include "shapes.h"


int main() {
    std::vector<float> a(64);
    const auto         c = steady(catenae::name<gain_t>(lag())) | steady(k_gain);
    reset(c, catenae::backing<gain_t>(a));
    return static_cast<const void*>(&c.stage<gain_t>()) == static_cast<const void*>(&c.stage<1>())
               ? 0
               : 1;
}
