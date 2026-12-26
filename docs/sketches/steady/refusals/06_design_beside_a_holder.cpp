// Copyright 2026 Timothy Place
//
// apply_design<T>() in that chain.

#include "shapes.h"


int main() {
    auto c = k_gain | steady(k_gain);
    catenae::apply_design<gain_t>(c, gain_t::design_type{0.25f, 0});
    return 0;
}
