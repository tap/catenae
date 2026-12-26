// Copyright 2026 Timothy Place
//
// The stage by the type steady<> holds.

#include "shapes.h"


int main() {
    auto c = delay_t{} | steady(k_gain);
    catenae::apply_design<gain_t>(c, gain_t::design_type{0.25f, 0});
    return static_cast<int>(c.latency_before<gain_t>().nominal);
}
