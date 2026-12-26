// Copyright 2026 Timothy Place
//
// Case 17's chain asked latency_before<T>(): it answers for the stage a control reaches.

#include "shapes.h"


int main() {
    const auto c = steady(k_gain) | delay_t{} | steady(catenae::name<gain_t>(swept_t{}));
    return static_cast<int>(c.latency_before<gain_t>().nominal) - 7;
}
